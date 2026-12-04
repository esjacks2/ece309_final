// tests/final/test_final.cpp — YOUR TEST SUITE (spec §8).
//
// You need at least 20 tests. The 8 examples below are given and count:
//   Memory  (4): heap, lru, bst, ctx
//   Policy  (2): pol x2
//   Skills  (2): graph, index
// Write at least 12 more of your own, covering the list in spec §8.
// Name tests <area>_<what> with the areas heap, lru, bst, ctx, pol, graph,
// index, so the summary groups them.
//
//   ./build/test_final              run everything
//   ./build/test_final lru_         only tests whose names start with lru_
//   ./build/test_final =lru_evicts_least_recently_used    one test, exactly
//   ./build/test_final --list       list test names
//
// If a sanitizer error (ASan/UBSan) aborts the run, the tests after it do
// not run: rerun the failing test alone with =its_name and read the FIRST
// stack frame that is in your own file.
//
// CHECK_EQ(a, b) prints both values when it fails (vectors too), so prefer
// it over CHECK(a == b).
//
// Helpers you can use (tests/test_helpers.h): TempDir, write_text,
// write_skill, FixedPolicy, ScriptedConfirmer, LinesInput, StringOutput,
// parse_ok, args1. ManualClock is in policy/policy.h.
#include <chrono>
#include <iostream>
#include <algorithm>
#include <random>
#include <stdexcept>
#include "../mini_test.h"
#include "../test_helpers.h"

#include "memory/context_builder.h"
#include "memory/memory_index.h"
#include "memory/memory_store.h"
#include "policy/policies.h"
#include "policy/policy_chain.h"
#include "skills/dep_graph.h"
#include "skills/skill_catalog.h"
#include "skills/skill_index.h"
#include "util/lru_cache.h"
#include "util/min_heap.h"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// =========================================================================
// Memory — 4 examples
// =========================================================================

// Example 1 (heap): items come back smallest first, duplicates included.
TEST(heap_pops_in_order) {
    MinHeap<int> h;
    for (int x : {5, 1, 4, 1, 3}) h.push(x);
    CHECK_EQ(h.size(), std::size_t{5});
    CHECK_EQ(h.top(), 1);
    std::vector<int> got;
    while (!h.empty()) got.push_back(h.pop());
    CHECK_EQ(got, (std::vector<int>{1, 1, 3, 4, 5}));
}

// Example 2 (lru): the least recently USED entry is evicted, and get()
// counts as a use.
TEST(lru_evicts_least_recently_used) {
    LruCache<std::string, int> c(2);
    c.put("a", 1);
    c.put("b", 2);
    REQUIRE(c.get("a") != nullptr);   // "a" is now the most recent
    c.put("c", 3);                    // full: "b" must go
    CHECK(c.contains("a"));
    CHECK(!c.contains("b"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "a"}));
    CHECK_EQ(c.stats().evictions, std::size_t{1});
}

// Example 3 (bst): removing a node with two children keeps the tree sorted,
// keeps every other record, and lowers size() by exactly one.
TEST(bst_remove_two_children) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 60, 80}) REQUIRE(t.insert(MemoryRecord{id, "m" + std::to_string(id)}));
    REQUIRE(t.remove(70));
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{30, 50, 60, 80}));
    CHECK(t.find(70) == nullptr);
    REQUIRE(t.find(80) != nullptr);
    CHECK_EQ(t.find(80)->text, std::string("m80"));
    CHECK_EQ(t.size(), std::size_t{4});
}

// Example 4 (ctx): the worked example in spec §4.4.
TEST(ctx_spec_example) {
    std::vector<ContextItem> items{
        {Role::System, 10, false},     // 0  protected
        {Role::User, 10, false},       // 1
        {Role::Assistant, 10, false},  // 2  dropped 3rd (oldest assistant)
        {Role::Tool, 10, false},       // 3  dropped 1st
        {Role::Assistant, 10, false},  // 4
        {Role::Tool, 10, false},       // 5  dropped 2nd
        {Role::User, 10, false},       // 6  recent: protected
        {Role::Assistant, 10, false}}; // 7  recent: protected
    ContextPlan p = select_context(items, 50, 2);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4, 6, 7}));
    CHECK_EQ(p.total_tokens, std::size_t{50});
    CHECK(!p.over_budget);
}

// =========================================================================
// Policy — 2 examples
// =========================================================================

// Example 5 (pol): the sliding window. A request exactly `window` seconds
// after an allowed one no longer counts it.
TEST(pol_rate_limit_window_boundary) {
    ManualClock clock(100);
    RateLimitPolicy p(2, 10.0, clock);   // at most 2 per 10 s
    CommandRequest req;
    req.program = "ls";
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 100
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 101
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Deny);    // t = 102: two in the window
    clock.advance(8);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 110: 100 has left (110 - 100 = 10)
    CHECK(p.tracked() <= 2u);
}

// Example 6 (pol): first Deny wins and later policies are not asked; with no
// Deny, the FIRST Ask is returned unchanged.
TEST(pol_chain_first_deny_stops_first_ask_wins) {
    auto ask1 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask1");
    auto ask2 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask2");
    PolicyChain chain;
    REQUIRE(chain.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "ok")));
    REQUIRE(chain.add(std::move(ask1)));
    REQUIRE(chain.add(std::move(ask2)));
    CommandRequest req;
    req.program = "git";
    Decision d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("ask1"));

    auto deny = std::make_unique<FixedPolicy>(Decision::Kind::Deny, "no");
    auto after = std::make_unique<FixedPolicy>(Decision::Kind::Allow, "after");
    FixedPolicy* after_ptr = after.get();   // still valid: the chain owns it now
    REQUIRE(chain.add(std::move(deny)));
    REQUIRE(chain.add(std::move(after)));
    d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("no"));
    CHECK_EQ(after_ptr->calls, 0);     // never evaluated: the chain stopped at the Deny
}

// =========================================================================
// Skills — 2 examples
// =========================================================================

// Example 7 (graph): post-order load order, and a cycle message that lists
// only the nodes still on the DFS path (b is already finished).
TEST(graph_order_and_cycle_message) {
    DepGraph g;
    for (const char* n : {"a", "b", "c", "d"}) g.add_node(n);
    g.add_edge("a", "b");   // a requires b
    g.add_edge("a", "c");
    g.add_edge("b", "d");
    g.add_edge("c", "d");   // diamond: d is reached twice, but it is not a cycle
    std::vector<std::string> order;
    std::string error;
    REQUIRE(g.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"d", "b", "c", "a"}));

    g.add_edge("c", "a");   // now a -> c -> a is a cycle
    CHECK(!g.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> c -> a"));
}

// Example 8 (index): rank by number of distinct query words; ties go to the
// smaller doc id.
TEST(index_ranking_and_ties) {
    SkillIndex ix;
    ix.add(0, "format numbers");
    ix.add(1, "csv report with table and numbers");
    ix.add(2, "table format");
    ix.add(3, "unrelated");
    CHECK_EQ(ix.search("csv table numbers", 10), (std::vector<std::size_t>{1, 0, 2}));
    CHECK_EQ(ix.search("format table", 1), (std::vector<std::size_t>{2}));
    REQUIRE(ix.postings("numbers") != nullptr);
    CHECK_EQ(*ix.postings("numbers"), (std::vector<std::size_t>{0, 1}));
}

// =========================================================================
// Your tests (at least 12 more). Spec §8 lists what they must cover.
// =========================================================================
// Test empty heap and top_k edge cases.
TEST(heap_empty_and_top_k) {
    MinHeap<int> h;

    CHECK(h.empty());
    CHECK_THROWS(h.top(), std::out_of_range);
    CHECK_THROWS(h.pop(), std::out_of_range);

    std::vector<int> nums{4, 1, 7, 2};

    CHECK(top_k(nums, 0).empty());
    CHECK_EQ(top_k(nums, 10),
             (std::vector<int>{7, 4, 2, 1}));
}

// Compare top_k with a full sort.
TEST(heap_random_comparison) {
    std::mt19937 rng(42);
    std::vector<int> nums;

    for (int i = 0; i < 1000; i++) {
        nums.push_back(static_cast<int>(rng() % 10000));
    }

    auto got = top_k(nums, 10);

    std::sort(nums.begin(), nums.end(), std::greater<int>());
    nums.resize(10);

    CHECK_EQ(got, nums);
}

// Test caches with capacities of zero and one.
TEST(lru_small_capacity) {
    LruCache<std::string, int> a(0);

    a.put("a", 1);
    CHECK_EQ(a.size(), std::size_t{0});
    CHECK(a.get("a") == nullptr);

    LruCache<std::string, int> b(1);

    b.put("a", 1);
    b.put("b", 2);

    CHECK(!b.contains("a"));
    CHECK(b.contains("b"));
    CHECK_EQ(b.stats().evictions, std::size_t{1});
}

// Test updating a key and checking stats.
TEST(lru_update_and_stats) {
    LruCache<std::string, int> c(2);

    c.put("a", 1);
    c.put("b", 2);
    c.put("a", 5);

    REQUIRE(c.get("a") != nullptr);
    CHECK_EQ(*c.get("a"), 5);
    CHECK(c.get("missing") == nullptr);

    c.put("c", 3);

    CHECK(!c.contains("b"));
    CHECK_EQ(c.stats().hits, std::size_t{2});
    CHECK_EQ(c.stats().misses, std::size_t{1});
    CHECK_EQ(c.stats().evictions, std::size_t{1});
}

// Test removing the head, middle and tail.
TEST(lru_erase_nodes) {
    LruCache<std::string, int> c(4);

    c.put("a", 1);
    c.put("b", 2);
    c.put("c", 3);
    c.put("d", 4);

    CHECK(c.erase("d"));
    CHECK_EQ(c.keys_mru_to_lru(),
             (std::vector<std::string>{"c", "b", "a"}));

    CHECK(c.erase("b"));
    CHECK_EQ(c.keys_mru_to_lru(),
             (std::vector<std::string>{"c", "a"}));

    CHECK(c.erase("a"));
    CHECK_EQ(c.keys_mru_to_lru(),
             (std::vector<std::string>{"c"}));

    CHECK(!c.erase("missing"));
}

// Test duplicate records and tree height.
TEST(bst_duplicate_and_height) {
    MemoryIndex t;

    CHECK_EQ(t.height(), std::size_t{0});

    REQUIRE(t.insert({50, "a"}));
    REQUIRE(t.insert({30, "b"}));
    REQUIRE(t.insert({70, "c"}));
    REQUIRE(t.insert({20, "d"}));

    CHECK(!t.insert({50, "duplicate"}));

    CHECK_EQ(t.size(), std::size_t{4});
    CHECK_EQ(t.height(), std::size_t{3});

    REQUIRE(t.find(50) != nullptr);
    CHECK_EQ(t.find(50)->text, std::string("a"));
}

// Test leaf, one-child and root removal.
TEST(bst_remove_cases) {
    MemoryIndex t;

    t.insert({50, "a"});
    t.insert({30, "b"});
    t.insert({70, "c"});
    t.insert({20, "d"});

    CHECK(t.remove(70));
    CHECK(t.remove(30));
    CHECK(t.remove(50));

    CHECK_EQ(t.size(), std::size_t{1});
    CHECK_EQ(t.height(), std::size_t{1});
    CHECK(t.find(20) != nullptr);

    CHECK(t.remove(20));
    CHECK_EQ(t.size(), std::size_t{0});
    CHECK(!t.remove(100));
}

// Protected items should survive even over budget.
TEST(ctx_protected_items) {
    std::vector<ContextItem> items{
        {Role::System, 10, false},
        {Role::Tool, 10, false},
        {Role::User, 10, true},
        {Role::Assistant, 10, false}
    };

    ContextPlan p = select_context(items, 20, 1);

    CHECK_EQ(p.keep,
             (std::vector<std::size_t>{0, 2, 3}));
    CHECK_EQ(p.total_tokens, std::size_t{30});
    CHECK(p.over_budget);

    p = select_context(items, 100, 1);

    CHECK_EQ(p.keep.size(), std::size_t{4});
    CHECK(!p.over_budget);
}

// Test allowlist, blocked patterns and confirmation.
TEST(pol_individual_policies) {
    AllowlistPolicy allow({"ls", "git"});
    ArgumentPatternPolicy pattern({";", "rm -rf", ""});
    ConfirmPolicy confirm({"git"});

    CommandRequest req;

    req.program = "ls";
    CHECK(allow.evaluate(req).kind == Decision::Kind::Allow);
    CHECK(pattern.evaluate(req).kind == Decision::Kind::Allow);
    CHECK(confirm.evaluate(req).kind == Decision::Kind::Allow);

    req.program = "rm";
    CHECK(allow.evaluate(req).kind == Decision::Kind::Deny);

    req.program = "git";
    CHECK(confirm.evaluate(req).kind == Decision::Kind::Ask);

    req.program = "rm -rf";
    CHECK(pattern.evaluate(req).kind == Decision::Kind::Deny);
}

// Test a policy chain inside another policy chain.
TEST(pol_nested_chain) {
    PolicyChain outer;

    auto inner = std::make_unique<PolicyChain>();

    inner->add(std::make_unique<FixedPolicy>(
        Decision::Kind::Allow, "allow"));

    inner->add(std::make_unique<FixedPolicy>(
        Decision::Kind::Ask, "ask"));

    outer.add(std::move(inner));

    CommandRequest req;
    req.program = "git";

    CHECK(outer.evaluate(req).kind == Decision::Kind::Ask);

    outer.add(std::make_unique<FixedPolicy>(
        Decision::Kind::Deny, "deny"));

    CHECK(outer.evaluate(req).kind == Decision::Kind::Deny);
}

// Test dependency chains, cycles and missing nodes.
TEST(graph_edge_cases) {
    DepGraph g;

    g.add_node("a");
    g.add_node("b");
    g.add_node("c");
    g.add_node("d");

    g.add_edge("a", "b");
    g.add_edge("b", "c");

    std::vector<std::string> order;
    std::string error;

    REQUIRE(g.order_from("a", &order, &error));

    CHECK_EQ(order,
             (std::vector<std::string>{"c", "b", "a"}));

    g.add_edge("d", "c");

    CHECK_EQ(g.dependents("c"),
             (std::vector<std::string>{"b", "d", "a"}));

    g.add_edge("c", "a");

    CHECK(!g.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> b -> c -> a"));

    DepGraph self;
    self.add_node("x");
    self.add_edge("x", "x");

    CHECK(!self.order_from("x", &order, &error));
    CHECK_EQ(error, std::string("cycle: x -> x"));

    DepGraph missing;
    missing.add_node("a");
    missing.add_edge("a", "gone");

    CHECK(!missing.order_from("a", &order, &error));
    CHECK_EQ(error,
             std::string("missing: gone (required by a)"));
}

// Repeated words should only count once per document.
TEST(index_duplicate_words) {
    SkillIndex ix;

    ix.add(0, "dog dog dog");
    ix.add(1, "dog cat");
    ix.add(2, "cat cat");

    REQUIRE(ix.postings("dog") != nullptr);

    CHECK_EQ(*ix.postings("dog"),
             (std::vector<std::size_t>{0, 1}));

    CHECK_EQ(ix.search("dog dog cat", 3),
             (std::vector<std::size_t>{1, 0, 2}));

    CHECK(ix.search("", 3).empty());
    CHECK(ix.search("missing", 3).empty());
    CHECK(ix.search("dog", 0).empty());
}



#include <chrono>
#include <iostream>
#include <algorithm>
#include <random>

// Compare heap performance against sorting.
TEST(heap_performance) {
    std::mt19937 rng(42);
    std::vector<int> nums;

    for (int i = 0; i < 100000; i++) {
        nums.push_back(static_cast<int>(rng() % 1000000));
    }

    auto copy = nums;

    auto start = std::chrono::steady_clock::now();

    auto result = top_k(nums, 10);

    auto end = std::chrono::steady_clock::now();

    double heap_time =
        std::chrono::duration<double, std::milli>(end - start).count();

    start = std::chrono::steady_clock::now();

    std::sort(copy.begin(), copy.end(), std::greater<int>());

    end = std::chrono::steady_clock::now();

    double sort_time =
        std::chrono::duration<double, std::milli>(end - start).count();

    copy.resize(10);

    CHECK_EQ(result, copy);

    std::cout << "\nHeap performance:\n";
    std::cout << "top_k: " << heap_time << " ms\n";
    std::cout << "std::sort: " << sort_time << " ms\n";
}

// Compare sequential and shuffled BST heights.
TEST(bst_performance) {
    MemoryIndex sequential;
    MemoryIndex shuffled;

    std::vector<std::uint64_t> ids;

    for (std::uint64_t i = 1; i <= 1000; i++) {
        sequential.insert({i, "memory"});
        ids.push_back(i);
    }

    std::mt19937 rng(42);

    std::shuffle(ids.begin(), ids.end(), rng);

    for (auto id : ids) {
        shuffled.insert({id, "memory"});
    }

    std::cout << "\nBST performance:\n";
    std::cout << "Sequential height: "
              << sequential.height() << "\n";

    std::cout << "Shuffled height: "
              << shuffled.height() << "\n";

    CHECK_EQ(sequential.size(), shuffled.size());
}

// Compare indexed search against linear search.
TEST(index_performance) {
    std::cout << "\nIndex performance:\n";

    for (std::size_t n : {100, 1000, 5000}) {
        SkillIndex index;
        std::vector<std::string> docs;

        for (std::size_t i = 0; i < n; i++) {
            std::string text = "general document example";

            if (i % 20 == 0) {
                text += " python";
            }

            if (i % 50 == 0) {
                text += " coding";
            }

            docs.push_back(text);
            index.add(i, text);
        }

        int trials = 100;

        double index_time = 0;
        double linear_time = 0;

        for (int i = 0; i < trials; i++) {
            auto start = std::chrono::steady_clock::now();

            auto indexed = index.search("python coding", 10);

            auto end = std::chrono::steady_clock::now();

            index_time += std::chrono::duration<double, std::milli>(
                end - start).count();

            start = std::chrono::steady_clock::now();

            auto linear = linear_search(docs, "python coding", 10);

            end = std::chrono::steady_clock::now();

            linear_time += std::chrono::duration<double, std::milli>(
                end - start).count();

            CHECK_EQ(indexed, linear);
        }

        std::cout << "Documents: " << n << "\n";
        std::cout << "Index average: "
                  << index_time / trials << " ms\n";

        std::cout << "Linear average: "
                  << linear_time / trials << " ms\n";
    }
}

int main(int argc, char** argv) { return mt::run_all(argc, argv); }
