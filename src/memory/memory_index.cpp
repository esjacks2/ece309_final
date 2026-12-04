// src/memory/memory_index.cpp — YOU IMPLEMENT. Spec §4.3.

#include "memory/memory_index.h"
#include <algorithm>
#include <utility>

MemoryIndex::~MemoryIndex() {
    // TODO: free every node (post-order: both children before the node).
    clear();
}

bool MemoryIndex::insert(MemoryRecord rec) {
    // TODO: walk down from root_ (smaller ids left, larger right). Equal id:
    // return false and change nothing. Otherwise attach a new Node where the
    // walk fell off the tree, ++count_, return true.
    // Clue: memory ids arrive as 1, 2, 3, ..., so the tree is one long right
    // spine. A loop handles 5,000 nodes easily; so does recursion.

    Node** current = &root_;

    while (*current != nullptr) {
        if (rec.id < (*current)->rec.id) {
            current = &((*current)->left);
        }
        else if (rec.id > (*current)->rec.id) {
            current = &((*current)->right);
        }
        else {
            return false;
        }
    }

    *current = new Node{std::move(rec), nullptr, nullptr};
    count_++;

    return true;
}

const MemoryRecord* MemoryIndex::find(std::uint64_t id) const {
    // TODO

    const Node* current = root_;

    while (current != nullptr) {
        if (id < current->rec.id) {
            current = current->left;
        }
        else if (id > current->rec.id) {
            current = current->right;
        }
        else {
            return &current->rec;
        }
    }

    return nullptr;
}

bool MemoryIndex::remove(std::uint64_t id) {
    // TODO: leaf, one child, two children (use the in-order successor or
    // predecessor). Spec Appendix C draws all three.
    // Clue: the successor (leftmost node of the right subtree) has no left
    // child but MAY have a right child: that child takes its place.
    // Clue: --count_ exactly once per successful remove. Counting inside
    // the helper AND here double-counts the two-children case.
    // Clue: when the removed node is the root, root_ itself must change.

    bool removed = false;

    root_ = remove_node(root_, id, &removed);

    if (removed) {
        count_--;
    }

    return removed;
}

std::size_t MemoryIndex::size() const noexcept { return count_; }

std::size_t MemoryIndex::height() const {
    // TODO: empty tree = 0, one node = 1, otherwise 1 + the taller child.

    return height_of(root_);
}

void MemoryIndex::for_each_in_order(const std::function<void(const MemoryRecord&)>& fn) const {
    // TODO: left subtree, then fn(node->rec), then right subtree.

    in_order(root_, fn);
}

void MemoryIndex::clear() {
    // TODO
    // Clue: after freeing the nodes, set root_ = nullptr and count_ = 0, or
    // the destructor frees them a second time.

    destroy(root_);

    root_ = nullptr;
    count_ = 0;
}

void MemoryIndex::destroy(Node* n) {
    if (n == nullptr) {
        return;
    }

    destroy(n->left);
    destroy(n->right);

    delete n;
}

std::size_t MemoryIndex::height_of(const Node* n) {
    if (n == nullptr) {
        return 0;
    }

    return 1 + std::max(height_of(n->left), height_of(n->right));
}

void MemoryIndex::in_order(
    const Node* n,
    const std::function<void(const MemoryRecord&)>& fn) {

    if (n == nullptr) {
        return;
    }

    in_order(n->left, fn);
    fn(n->rec);
    in_order(n->right, fn);
}

MemoryIndex::Node* MemoryIndex::remove_node(
    Node* n, std::uint64_t id, bool* removed) {

    if (n == nullptr) {
        return nullptr;
    }

    if (id < n->rec.id) {
        n->left = remove_node(n->left, id, removed);
    }
    else if (id > n->rec.id) {
        n->right = remove_node(n->right, id, removed);
    }
    else {
        *removed = true;

        if (n->left == nullptr) {
            Node* temp = n->right;
            delete n;
            return temp;
        }

        if (n->right == nullptr) {
            Node* temp = n->left;
            delete n;
            return temp;
        }

        Node* successor = n->right;

        while (successor->left != nullptr) {
            successor = successor->left;
        }

        n->rec = successor->rec;

        bool ignored = false;

        n->right = remove_node(
            n->right, successor->rec.id, &ignored);
    }

    return n;
}