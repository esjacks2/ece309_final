# Final Project Design Log
**Author:** <Erik Jackson> · **P2 code used:** <instructor reference> · **P3 code used:** <instructor reference>
**Tools used:** <Chat GPT for linux terminal commands and slight debugging in testbench>

\
## 1. LRU cache: why get and put are O(1)
I implemented the LRU cache using a double linked list and unordered map. Mapt stores the keys and pointers to corresponding nodes, while the list tracled the order of nodes that were used with the tail being the least recently used and the head being the most recent. When the get() finds the middle node call it "X", the previous node next pointeris swapped to the middle node previous pointer. Both pointers of X are then set to null. WHen i move X to the front, the previous pointer becomes null and its next is set to current head and the old head previous pointer is set to X and head is set to X. WHen put() needs to evict a nodde the tails previous node next pointer is set to null and tail is set to the previous node. The removed node pointer are removes and its key is taken off the map. If it was the only node, both head and tail become null. The new node is inserted at the front by changing its pointers, the old head previous pointer and head. if it was empty, tail is set to the new node too. BOth are O(1) because the map provides direct access to nodes and number of pointer changes does not increase with the size of cache. Searching through the whole list would take O(n).

## 2. Heap and top_k
Fo the min heap I used a vector to store values with the smallest value always being at the top. When value is added I use sift_up() to move it up the heap until its in the right spot. When removing a value I replace it with the last value and use sift_down() to put it back in order. For top_k() I only keep k values in the heap. Once the heap is full I compare each new value to the smallest value already in the heap and if its larger I remove the smallest and add the new one. This makes it O(n log k) instead of O(n log n) because I am not sorting every single value and the heap never has more than k values in it.

I tested this using 100,000 random numbers and finding the 10 largest numbers.

Method                   Time (ms)
-----------------------------------
top_k                     8.01297
std::sort                 60.7827

The heap ended up being about 7.59 times faster than sorting. This makes sense cause sorting puts every value in order even though I only needed 10 of them.

## 3. BST height
For the memory index used a binary search tree where the nodes are sorted based on ID of the memory. If the ID is smaller than the current nodes ID it goes left and if its larger it goes right. I tested two different trees with 1000 IDs, one where I inserted them in order and the other where I shuffled them first.

Insertion order                    Height
-----------------------------------------
Sequential                          1000
Shuffled                              22

sequential tree ended up having a height of 1000 because every new value was greater than the last one so it always went to the right. the tree pretty much acts like a linked list and finding a value could take O(n). The shuffled tree had a height of only 22 because the values were inserted on both sides of the nodes. Using an AVL tree could fix this by rotating when a side of the tree gets too big 



## 4. Three colors in DFS
the reason for using three colors is to keep track of which nodes I have visited and which ones its still going through. White means I havent visited the node, gray means I am currently going through it and black means I have finished going through it. An example would be if A needs B and C and both B and C require D. When going through B I would visit D and finish it before going through C. when C also goes to D it would already be black meaning I dont need to go through it again. If I only used visited and not visited, the program could mistake this for a cycle even though it wasnt one. If I reach a gray node then I know there is a cycle because that node is still part of the current path.

## 5. Inverted index vs. linear scan
For the inverted index I stored the words and the IDs of the documents that contain those words. When searching for something I only have to go through the lists of documents containing the words I searched for instead of going through every document. I count how many of the searched words each document contains and then use top_k() to get the best results. If two documents have the same score the one with the smaller ID comes first. I ran each search 100 times and took the average time.

| documents | index (ms/query) | linear (ms/query) |
|---|---|---|
| 100 | 0.0325371| 0.954321|
| 1,000 | 0.115112| 9.45334|
| 5,000 | 0.354265| 47.0892|


both mehtods slowed down as more documents were added but the linear search slowed down a lot faster. With 5000 documents the index was about 133 times faster. The drawback would be that index needs more memory to store words and document ID's
## 6. Threat model
the policy chain checks if the program is valid, if it hsa blocked patterns, if it needs confirmation and if too many commands have been made in a short time. One problem with this is that even if a program is allowed it doesnt mean everything it can do is safe. For example python3 could be allowed but still be used to make changes to files. The current program only simulates running commands but if it actually ran them I would want to add more restrictions to what files and resources the program can access or change.

## 7. What I would design differently
I would probably use an AVL tree instead of a normal BST. The difference between tree heights made me realize how ,iuch slower a BST could get with the memory ID's bein stored in order. I couldve added more code to handle rotations when addding and removing nodes to prevent the tree from growing only on one side, and i would also test it with larger amounts of data to see if they start slowing down and where

