// DataStructures.h
// All six data structures of PulsePath, written by hand (no STL containers):
//   1. LinkedList   2. Queue   3. Heap   4. HashTable   5. AVLTree   6. Graph
// plus a merge sort for the "sort cases" feature.
#pragma once
#include <string>
#include <algorithm>   // only for std::max / std::swap
using namespace std;

// =====================================================================
// 1. LINKED LIST  - used for each case's timeline and for hash buckets
// =====================================================================
template <typename T>
class LinkedList {
public:
    struct Node {
        T data;
        Node* next;
        Node(const T& value) : data(value), next(nullptr) {}
    };

private:
    Node* head;
    Node* tail;
    int count;

public:
    LinkedList() : head(nullptr), tail(nullptr), count(0) {}
    ~LinkedList() { clear(); }

    // A list owns its nodes, so copying is not allowed.
    LinkedList(const LinkedList&) = delete;
    LinkedList& operator=(const LinkedList&) = delete;

    // Add at the end - O(1) because we keep a tail pointer.
    void append(const T& value) {
        Node* node = new Node(value);
        if (tail == nullptr) {
            head = tail = node;
        } else {
            tail->next = node;
            tail = node;
        }
        count++;
    }

    // Remove one specific node (found earlier by walking the list).
    bool removeNode(Node* target) {
        Node* previous = nullptr;
        Node* current = head;
        while (current != nullptr && current != target) {
            previous = current;
            current = current->next;
        }
        if (current == nullptr) return false;

        if (previous == nullptr) head = current->next;
        else previous->next = current->next;
        if (current == tail) tail = previous;

        delete current;
        count--;
        return true;
    }

    void clear() {
        while (head != nullptr) {
            Node* next = head->next;
            delete head;
            head = next;
        }
        tail = nullptr;
        count = 0;
    }

    Node* getHead() const { return head; }
    int size() const { return count; }
    bool isEmpty() const { return count == 0; }
};

// =====================================================================
// 2. QUEUE  - first come, first served (incoming emergency calls)
// =====================================================================
template <typename T>
class Queue {
private:
    struct Node {
        T data;
        Node* next;
        Node(const T& value) : data(value), next(nullptr) {}
    };

    Node* frontNode;
    Node* backNode;
    int count;

public:
    Queue() : frontNode(nullptr), backNode(nullptr), count(0) {}
    ~Queue() {
        T unused;
        while (dequeue(unused)) {}
    }
    Queue(const Queue&) = delete;
    Queue& operator=(const Queue&) = delete;

    void enqueue(const T& value) {
        Node* node = new Node(value);
        if (backNode == nullptr) frontNode = backNode = node;
        else {
            backNode->next = node;
            backNode = node;
        }
        count++;
    }

    // Takes the oldest item. Returns false when the queue is empty.
    bool dequeue(T& result) {
        if (frontNode == nullptr) return false;
        Node* old = frontNode;
        result = old->data;
        frontNode = old->next;
        if (frontNode == nullptr) backNode = nullptr;
        delete old;
        count--;
        return true;
    }

    bool isEmpty() const { return count == 0; }
    int size() const { return count; }
};

// =====================================================================
// 3. HEAP  - one class for both uses:
//    * max-heap of waiting cases (most severe first)
//    * min-heap inside Dijkstra's algorithm
//    The only difference is the comparison function we pass in.
//    comesBefore(a, b) must return true if a should leave the heap before b.
// =====================================================================
template <typename T>
class Heap {
public:
    typedef bool (*Compare)(const T&, const T&);

private:
    T* items;          // dynamic array that stores the tree level by level
    int count;
    int capacity;
    Compare comesBefore;

    void grow() {
        capacity *= 2;
        T* bigger = new T[capacity];
        for (int i = 0; i < count; i++) bigger[i] = items[i];
        delete[] items;
        items = bigger;
    }

    // Move an item up until its parent comes before it.
    void moveUp(int i) {
        while (i > 0) {
            int parent = (i - 1) / 2;
            if (comesBefore(items[i], items[parent])) {
                swap(items[i], items[parent]);
                i = parent;
            } else break;
        }
    }

    // Move an item down until both children come after it.
    void moveDown(int i) {
        while (true) {
            int left = 2 * i + 1;
            int right = 2 * i + 2;
            int best = i;
            if (left < count && comesBefore(items[left], items[best])) best = left;
            if (right < count && comesBefore(items[right], items[best])) best = right;
            if (best == i) break;
            swap(items[i], items[best]);
            i = best;
        }
    }

public:
    Heap(Compare compareFunction, int startCapacity = 16)
        : items(new T[startCapacity]), count(0), capacity(startCapacity), comesBefore(compareFunction) {}
    ~Heap() { delete[] items; }
    Heap(const Heap&) = delete;
    Heap& operator=(const Heap&) = delete;

    void push(const T& value) {            // O(log n)
        if (count == capacity) grow();
        items[count] = value;
        moveUp(count);
        count++;
    }

    bool peek(T& result) const {           // O(1)
        if (count == 0) return false;
        result = items[0];
        return true;
    }

    bool pop(T& result) {                  // O(log n)
        if (count == 0) return false;
        result = items[0];
        count--;
        if (count > 0) {
            items[0] = items[count];
            moveDown(0);
        }
        return true;
    }

    // Used to cancel or change a waiting case: delete the item at position i.
    bool removeAt(int i) {
        if (i < 0 || i >= count) return false;
        count--;
        if (i < count) {
            items[i] = items[count];
            moveUp(i);
            moveDown(i);
        }
        return true;
    }

    T& at(int i) { return items[i]; }
    int size() const { return count; }
    bool isEmpty() const { return count == 0; }
};

// =====================================================================
// 4. HASH TABLE  - find a case / ambulance / hospital by its ID in O(1)
//    Collisions are handled by chaining: every bucket is a LinkedList.
//    The table owns the objects it stores and deletes them at the end.
// =====================================================================
template <typename V>
class HashTable {
private:
    struct Entry {
        int key;
        V* value;
        Entry() : key(0), value(nullptr) {}
    };

    LinkedList<Entry>* buckets;
    int bucketCount;
    int count;

    int bucketOf(int key) const {
        int index = key % bucketCount;
        if (index < 0) index += bucketCount;
        return index;
    }

public:
    HashTable(int numberOfBuckets = 101)
        : buckets(new LinkedList<Entry>[numberOfBuckets]), bucketCount(numberOfBuckets), count(0) {}

    ~HashTable() {
        for (int b = 0; b < bucketCount; b++) {
            for (auto* node = buckets[b].getHead(); node != nullptr; node = node->next)
                delete node->data.value;
        }
        delete[] buckets;
    }
    HashTable(const HashTable&) = delete;
    HashTable& operator=(const HashTable&) = delete;

    // Returns false (and stores nothing) if the key already exists.
    bool insert(int key, V* value) {
        if (find(key) != nullptr) return false;
        Entry entry;
        entry.key = key;
        entry.value = value;
        buckets[bucketOf(key)].append(entry);
        count++;
        return true;
    }

    // Returns nullptr if the key is not in the table.
    V* find(int key) const {
        for (auto* node = buckets[bucketOf(key)].getHead(); node != nullptr; node = node->next) {
            if (node->data.key == key) return node->data.value;
        }
        return nullptr;
    }

    bool remove(int key) {
        LinkedList<Entry>& bucket = buckets[bucketOf(key)];
        for (auto* node = bucket.getHead(); node != nullptr; node = node->next) {
            if (node->data.key == key) {
                delete node->data.value;
                bucket.removeNode(node);
                count--;
                return true;
            }
        }
        return false;
    }

    // Copies every stored pointer into 'out' (room for maxCount) and returns how many.
    int getAll(V** out, int maxCount) const {
        int n = 0;
        for (int b = 0; b < bucketCount; b++) {
            for (auto* node = buckets[b].getHead(); node != nullptr && n < maxCount; node = node->next)
                out[n++] = node->data.value;
        }
        return n;
    }

    int size() const { return count; }
};

// =====================================================================
// 5. AVL TREE  - the pool of FREE ambulances (stores ambulance IDs)
//    A self-balancing binary search tree: insert, remove and search are
//    always O(log n). An in-order walk lists the IDs from small to large.
// =====================================================================
class AVLTree {
private:
    struct Node {
        int key;
        int height;
        Node* left;
        Node* right;
        Node(int k) : key(k), height(1), left(nullptr), right(nullptr) {}
    };

    Node* root;
    int count;

    static int heightOf(Node* n) { return n ? n->height : 0; }
    static void updateHeight(Node* n) { n->height = 1 + max(heightOf(n->left), heightOf(n->right)); }
    static int balanceOf(Node* n) { return heightOf(n->left) - heightOf(n->right); }

    static Node* rotateRight(Node* y) {
        Node* x = y->left;
        y->left = x->right;
        x->right = y;
        updateHeight(y);
        updateHeight(x);
        return x;
    }

    static Node* rotateLeft(Node* x) {
        Node* y = x->right;
        x->right = y->left;
        y->left = x;
        updateHeight(x);
        updateHeight(y);
        return y;
    }

    // Fixes the tree at node n if it became lopsided.
    static Node* rebalance(Node* n) {
        updateHeight(n);
        int balance = balanceOf(n);
        if (balance > 1) {                                   // left side too tall
            if (balanceOf(n->left) < 0) n->left = rotateLeft(n->left);
            return rotateRight(n);
        }
        if (balance < -1) {                                  // right side too tall
            if (balanceOf(n->right) > 0) n->right = rotateRight(n->right);
            return rotateLeft(n);
        }
        return n;
    }

    Node* insertNode(Node* n, int key, bool& added) {
        if (n == nullptr) {
            added = true;
            return new Node(key);
        }
        if (key < n->key) n->left = insertNode(n->left, key, added);
        else if (key > n->key) n->right = insertNode(n->right, key, added);
        else return n;                                       // already there
        return rebalance(n);
    }

    Node* removeNode(Node* n, int key, bool& removed) {
        if (n == nullptr) return nullptr;
        if (key < n->key) n->left = removeNode(n->left, key, removed);
        else if (key > n->key) n->right = removeNode(n->right, key, removed);
        else {
            removed = true;
            if (n->left == nullptr || n->right == nullptr) { // zero or one child
                Node* child = n->left ? n->left : n->right;
                delete n;
                return child;
            }
            Node* next = n->right;                           // two children: use the
            while (next->left) next = next->left;            // smallest key on the right
            n->key = next->key;
            bool ignore = false;
            n->right = removeNode(n->right, next->key, ignore);
        }
        return rebalance(n);
    }

    void destroy(Node* n) {
        if (n == nullptr) return;
        destroy(n->left);
        destroy(n->right);
        delete n;
    }

    void walkInOrder(Node* n, int* out, int& position) const {
        if (n == nullptr) return;
        walkInOrder(n->left, out, position);
        out[position++] = n->key;
        walkInOrder(n->right, out, position);
    }

public:
    AVLTree() : root(nullptr), count(0) {}
    ~AVLTree() { destroy(root); }
    AVLTree(const AVLTree&) = delete;
    AVLTree& operator=(const AVLTree&) = delete;

    bool insert(int key) {
        bool added = false;
        root = insertNode(root, key, added);
        if (added) count++;
        return added;
    }

    bool remove(int key) {
        bool removed = false;
        root = removeNode(root, key, removed);
        if (removed) count--;
        return removed;
    }

    bool contains(int key) const {
        Node* n = root;
        while (n != nullptr) {
            if (key == n->key) return true;
            n = (key < n->key) ? n->left : n->right;
        }
        return false;
    }

    // Fills 'out' with all keys in increasing order and returns how many.
    int getInOrder(int* out) const {
        int position = 0;
        walkInOrder(root, out, position);
        return position;
    }

    int size() const { return count; }
    bool isEmpty() const { return count == 0; }
    int getHeight() const { return heightOf(root); }
};

// =====================================================================
// 6. WEIGHTED GRAPH  - the city map (adjacency lists)
//    Each place is a vertex, each road is an edge weighted by travel time.
// =====================================================================
const int MAX_PLACES = 50;
const int INFINITE_TIME = 1000000000;

// One entry in Dijkstra's min-heap.
struct DistNode {
    int place;
    int distance;
    DistNode() : place(0), distance(0) {}
    DistNode(int p, int d) : place(p), distance(d) {}
};

inline bool closerFirst(const DistNode& a, const DistNode& b) {
    return a.distance < b.distance;
}

class Graph {
private:
    struct Road {
        int to;
        int minutes;
        Road* next;
        Road(int t, int m, Road* n) : to(t), minutes(m), next(n) {}
    };

    string names[MAX_PLACES];
    int xPos[MAX_PLACES];
    int yPos[MAX_PLACES];
    Road* roads[MAX_PLACES];      // head of each place's adjacency list
    int placeCount;

public:
    Graph() : placeCount(0) {
        for (int i = 0; i < MAX_PLACES; i++) roads[i] = nullptr;
    }

    ~Graph() {
        for (int i = 0; i < placeCount; i++) {
            Road* r = roads[i];
            while (r != nullptr) {
                Road* next = r->next;
                delete r;
                r = next;
            }
        }
    }
    Graph(const Graph&) = delete;
    Graph& operator=(const Graph&) = delete;

    // Returns the new place's number, or -1 if the map is full or the name is taken.
    int addPlace(const string& name, int x, int y) {
        if (placeCount >= MAX_PLACES || findPlace(name) != -1) return -1;
        names[placeCount] = name;
        xPos[placeCount] = x;
        yPos[placeCount] = y;
        return placeCount++;
    }

    // Roads work in both directions, so we add two edges.
    bool addRoad(int a, int b, int minutes) {
        if (a < 0 || b < 0 || a >= placeCount || b >= placeCount) return false;
        if (a == b || minutes <= 0) return false;
        if (getRoadTime(a, b) != -1) return false;           // road already exists
        roads[a] = new Road(b, minutes, roads[a]);
        roads[b] = new Road(a, minutes, roads[b]);
        return true;
    }

    int findPlace(const string& name) const {
        for (int i = 0; i < placeCount; i++)
            if (names[i] == name) return i;
        return -1;
    }

    // Travel time of the direct road a-b, or -1 if there is none.
    int getRoadTime(int a, int b) const {
        if (a < 0 || a >= placeCount) return -1;
        for (Road* r = roads[a]; r != nullptr; r = r->next)
            if (r->to == b) return r->minutes;
        return -1;
    }

    // Lists the neighbours of a place (used for drawing and saving the map).
    int getNeighbours(int place, int* neighbourIds, int* minutes) const {
        int n = 0;
        for (Road* r = roads[place]; r != nullptr; r = r->next) {
            neighbourIds[n] = r->to;
            minutes[n] = r->minutes;
            n++;
        }
        return n;
    }

    bool isValidPlace(int p) const { return p >= 0 && p < placeCount; }
    int getPlaceCount() const { return placeCount; }
    const string& getName(int p) const { return names[p]; }
    int getX(int p) const { return xPos[p]; }
    int getY(int p) const { return yPos[p]; }

    // Dijkstra from 'source'. Fills dist[] with travel times and previous[]
    // with the place we came from. Because roads go both ways, one run gives
    // the distance to every ambulance and every hospital.   O((V+E) log V)
    void shortestPaths(int source, int* dist, int* previous) const {
        for (int i = 0; i < placeCount; i++) {
            dist[i] = INFINITE_TIME;
            previous[i] = -1;
        }

        Heap<DistNode> toVisit(closerFirst);
        dist[source] = 0;
        toVisit.push(DistNode(source, 0));

        DistNode current;
        while (toVisit.pop(current)) {
            if (current.distance > dist[current.place]) continue;   // old, outdated entry
            for (Road* r = roads[current.place]; r != nullptr; r = r->next) {
                int newDistance = current.distance + r->minutes;
                if (newDistance < dist[r->to]) {
                    dist[r->to] = newDistance;
                    previous[r->to] = current.place;
                    toVisit.push(DistNode(r->to, newDistance));
                }
            }
        }
    }

    // Builds the route source -> target from the 'previous' array.
    // Returns the number of places on the route, or 0 if target is unreachable.
    int buildPath(const int* previous, int source, int target, int* path) const {
        if (!isValidPlace(source) || !isValidPlace(target)) return 0;

        int backwards[MAX_PLACES];
        int length = 0;
        int current = target;
        while (current != -1 && length < MAX_PLACES) {
            backwards[length++] = current;
            if (current == source) break;
            current = previous[current];
        }
        if (backwards[length - 1] != source) return 0;

        for (int i = 0; i < length; i++) path[i] = backwards[length - 1 - i];
        return length;
    }
};

// =====================================================================
// MERGE SORT  - used to sort cases by severity, waiting time or ID
//    comesBefore(a, b) is true if a must appear before b.  O(n log n)
// =====================================================================
template <typename T>
void mergeParts(T* data, T* temp, int left, int middle, int right, bool (*comesBefore)(const T&, const T&)) {
    int i = left, j = middle + 1, k = left;
    while (i <= middle && j <= right) {
        if (comesBefore(data[j], data[i])) temp[k++] = data[j++];
        else temp[k++] = data[i++];            // equal items keep their order (stable)
    }
    while (i <= middle) temp[k++] = data[i++];
    while (j <= right) temp[k++] = data[j++];
    for (int x = left; x <= right; x++) data[x] = temp[x];
}

template <typename T>
void mergeSortParts(T* data, T* temp, int left, int right, bool (*comesBefore)(const T&, const T&)) {
    if (left >= right) return;
    int middle = (left + right) / 2;
    mergeSortParts(data, temp, left, middle, comesBefore);
    mergeSortParts(data, temp, middle + 1, right, comesBefore);
    mergeParts(data, temp, left, middle, right, comesBefore);
}

template <typename T>
void mergeSort(T* data, int n, bool (*comesBefore)(const T&, const T&)) {
    if (n < 2) return;
    T* temp = new T[n];
    mergeSortParts(data, temp, 0, n - 1, comesBefore);
    delete[] temp;
}