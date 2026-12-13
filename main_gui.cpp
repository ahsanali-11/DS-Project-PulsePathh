// main_gui.cpp
// Complete PulsePath application (Data Structures, Models, Engine, FileManager, and SFML 3 GUI)
// consolidated into a single source file.
//
// How to use:
//   * Click a place on the map to select it, then press "Add" to report an emergency there.
//   * Click a row in the case list to select a case (then Edit / Cancel work on it).
//   * Start/Pause runs the simulation (1 minute per second). Step = one minute.
//   * Mouse wheel over the case list scrolls it.

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
using namespace std;

// Helpers.h
// Small text helpers used by the file manager, the console and the GUI.

inline bool isBlank(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

// Removes spaces, tabs and line endings from both ends of a string.
inline string trimText(const string& text) {
    int start = 0;
    int end = (int)text.size() - 1;
    while (start <= end && isBlank(text[start])) start++;
    while (end >= start && isBlank(text[end])) end--;
    return text.substr(start, end - start + 1);
}

// Safe string -> int conversion. Returns false if the text is not a whole number.
inline bool textToInt(const string& text, int& result) {
    string t = trimText(text);
    if (t.empty() || t.size() > 9) return false;

    int i = 0;
    bool negative = false;
    if (t[0] == '-') {
        negative = true;
        i = 1;
        if (t.size() == 1) return false;
    }

    int value = 0;
    for (; i < (int)t.size(); i++) {
        if (t[i] < '0' || t[i] > '9') return false;
        value = value * 10 + (t[i] - '0');
    }
    result = negative ? -value : value;
    return true;
}

// Splits "a,b,c" into parts. Only the first maxParts pieces are stored,
// but the return value is the real number of pieces, so the caller can
// check that a line has exactly the expected number of fields.
inline int splitLine(const string& line, char separator, string* parts, int maxParts) {
    int count = 0;
    int start = 0;
    while (true) {
        size_t pos = line.find(separator, start);
        string piece = (pos == string::npos) ? line.substr(start) : line.substr(start, pos - start);
        if (count < maxParts) parts[count] = trimText(piece);
        count++;
        if (pos == string::npos) break;
        start = (int)pos + 1;
    }
    return count;
}

// DataStructures.h
// All six data structures of PulsePath, written by hand (no STL containers):
//   1. LinkedList   2. Queue   3. Heap   4. HashTable   5. AVLTree   6. Graph
// plus a merge sort for the "sort cases" feature.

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

// Models.h
// The three "real world" objects of PulsePath: Case, Ambulance and Hospital.

// ---------------------------------------------------------------------
// CASE  - one emergency / patient record
// ---------------------------------------------------------------------
enum CaseStatus {
    CASE_WAITING,          // in the heap, waiting for a free ambulance
    CASE_AMBULANCE_ON_WAY, // an ambulance is driving to the patient
    CASE_PICKED_UP,        // patient is in the ambulance, no hospital bed yet
    CASE_TO_HOSPITAL,      // driving to the hospital
    CASE_DELIVERED,        // currently admitted in hospital
    CASE_DISCHARGED,       // discharged from hospital (kept in records)
    CASE_CANCELLED         // cancelled before admission (kept in records)
};

inline string caseStatusName(int status) {
    switch (status) {
        case CASE_WAITING:          return "WAITING";
        case CASE_AMBULANCE_ON_WAY: return "AMBULANCE_ON_WAY";
        case CASE_PICKED_UP:        return "PICKED_UP";
        case CASE_TO_HOSPITAL:      return "TO_HOSPITAL";
        case CASE_DELIVERED:        return "DELIVERED";
        case CASE_DISCHARGED:       return "DISCHARGED";
        case CASE_CANCELLED:        return "CANCELLED";
    }
    return "UNKNOWN";
}

class Case {
public:
    int id;
    string patientName;
    int age;
    int severity;          // 1 (low) to 3 (high)
    int place;             // where the patient is
    int status;
    int callTime;          // minute when the emergency was reported
    int pickupTime;        // minute the ambulance reached the patient (-1 = not yet)
    int deliveredTime;     // minute the patient reached the hospital (-1 = not yet)
    int waitedMinutes;     // waiting time so far (final once picked up)
    int ambulanceId;       // 0 = none
    int hospitalId;        // 0 = none
    LinkedList<string> timeline;   // called -> sent -> picked up -> delivered

    Case(int caseId, const string& name, int patientAge, int caseSeverity, int patientPlace, int now)
        : id(caseId), patientName(name), age(patientAge), severity(caseSeverity), place(patientPlace),
          status(CASE_WAITING), callTime(now), pickupTime(-1), deliveredTime(-1),
          waitedMinutes(0), ambulanceId(0), hospitalId(0) {}

    void addEvent(int time, const string& text) {
        timeline.append("min " + to_string(time) + ": " + text);
    }

    // Minutes between the call and the ambulance arriving (-1 if not picked up yet).
    int responseTime() const {
        if (pickupTime < 0) return -1;
        return pickupTime - callTime;
    }
};

// ---------------------------------------------------------------------
// HOSPITAL
// ---------------------------------------------------------------------
class Hospital {
public:
    int id;
    int place;
    int totalBeds;
    int freeBeds;

    Hospital(int hospitalId, int hospitalPlace, int total, int free)
        : id(hospitalId), place(hospitalPlace), totalBeds(total), freeBeds(free) {}

    bool hasFreeBed() const { return freeBeds > 0; }
};

// ---------------------------------------------------------------------
// AMBULANCE
// ---------------------------------------------------------------------
enum AmbulanceState {
    AMB_FREE,
    AMB_TO_PATIENT,
    AMB_TO_HOSPITAL,
    AMB_WAITING_FOR_BED   // has a patient on board but every hospital is full
};

inline string ambulanceStateName(int state) {
    switch (state) {
        case AMB_FREE:            return "FREE";
        case AMB_TO_PATIENT:      return "TO_PATIENT";
        case AMB_TO_HOSPITAL:     return "TO_HOSPITAL";
        case AMB_WAITING_FOR_BED: return "WAITING_FOR_BED";
    }
    return "UNKNOWN";
}

class Ambulance {
public:
    int id;
    int stationPlace;      // home station (saved in ambulances.csv)
    int currentPlace;      // the place it is at, or has just left
    int state;
    int caseId;            // case it is serving (0 = none)

    // The route it is driving: path[0..pathLength-1] are place numbers.
    int path[MAX_PLACES];
    int pathLength;
    int pathIndex;         // which place of the path we are at
    int minutesLeft;       // minutes until the next place
    int segmentTime;       // total minutes of the current road

    Ambulance(int ambulanceId, int station)
        : id(ambulanceId), stationPlace(station), currentPlace(station), state(AMB_FREE),
          caseId(0), pathLength(0), pathIndex(0), minutesLeft(0), segmentTime(0) {}

    void startTrip(const int* newPath, int length, int firstRoadMinutes) {
        for (int i = 0; i < length; i++) path[i] = newPath[i];
        pathLength = length;
        pathIndex = 0;
        currentPlace = path[0];
        minutesLeft = (length > 1) ? firstRoadMinutes : 0;
        segmentTime = minutesLeft;
    }

    bool isMoving() const {
        return (state == AMB_TO_PATIENT || state == AMB_TO_HOSPITAL) && pathIndex < pathLength - 1;
    }

    // How far along the current road (0.0 to 1.0). The GUI uses this to
    // draw the ambulance smoothly. tickFraction is the part of the current
    // minute that has already passed.
    float progressOnRoad(float tickFraction) const {
        if (segmentTime <= 0) return 0.0f;
        float done = (float)(segmentTime - minutesLeft) + tickFraction;
        float fraction = done / (float)segmentTime;
        if (fraction < 0.0f) fraction = 0.0f;
        if (fraction > 1.0f) fraction = 1.0f;
        return fraction;
    }
};

// Dispatcher.h
// The ENGINE layer of PulsePath. It decides everything (which case is served,
// which ambulance goes, which hospital is chosen) and runs the simulation.
// It contains no GUI code, so it can be tested from the console.
//
// Data structures used here:
//   Queue      incomingCalls      new calls wait here first
//   Heap       waitingCases       most severe case on top
//   AVLTree    freeAmbulances     IDs of ambulances that are free
//   HashTable  cases / ambulances / hospitals   find an object by its ID
//   Graph      city               roads + Dijkstra
//   LinkedList (inside Case)      the timeline of each case

const int MAX_CASES = 1000;
const int MAX_AMBULANCES = 50;
const int MAX_HOSPITALS = 20;
const int LOG_SIZE = 20;

enum SortMode { SORT_BY_ID = 0, SORT_BY_SEVERITY = 1, SORT_BY_WAIT = 2 };

class Dispatcher {
private:
    Graph city;
    HashTable<Case> cases;
    HashTable<Ambulance> ambulances;
    HashTable<Hospital> hospitals;
    Queue<Case*> incomingCalls;
    Heap<Case*> waitingCases;
    AVLTree freeAmbulances;

    int clock;            // simulation time in minutes
    int nextCaseId;

    string eventLog[LOG_SIZE];   // the last few things that happened
    int logCount;
    int totalLogged;

    // ---------- comparison functions for the heap and the merge sort ----------
    // Most severe first; if equal, the case that called earlier goes first.
    static bool moreUrgent(Case* const& a, Case* const& b) {
        if (a->severity != b->severity) return a->severity > b->severity;
        if (a->callTime != b->callTime) return a->callTime < b->callTime;
        return a->id < b->id;
    }
    static bool lowerId(Case* const& a, Case* const& b) { return a->id < b->id; }
    static bool longerWait(Case* const& a, Case* const& b) {
        if (a->waitedMinutes != b->waitedMinutes) return a->waitedMinutes > b->waitedMinutes;
        return a->id < b->id;
    }

    static void reverseArray(int* data, int n) {
        for (int i = 0; i < n / 2; i++) swap(data[i], data[n - 1 - i]);
    }

    void addLog(const string& text) {
        string line = "[min " + to_string(clock) + "] " + text;
        if (logCount < LOG_SIZE) {
            eventLog[logCount++] = line;
        } else {
            for (int i = 1; i < LOG_SIZE; i++) eventLog[i - 1] = eventLog[i];
            eventLog[LOG_SIZE - 1] = line;
        }
        totalLogged++;
    }

    // Moves calls from the queue into the priority heap (first come, first in).
    void flushIncoming() {
        Case* c = nullptr;
        while (incomingCalls.dequeue(c)) {
            if (c->status == CASE_WAITING) waitingCases.push(c);
        }
    }

    void updateWaitingTimes() {
        Case* list[MAX_CASES];
        int n = cases.getAll(list, MAX_CASES);
        for (int i = 0; i < n; i++) {
            Case* c = list[i];
            if (c->pickupTime < 0 && c->status != CASE_CANCELLED)
                c->waitedMinutes = clock - c->callTime;
        }
    }

    // Among the free ambulances, picks the one with the smallest travel time.
    // 'dist' comes from Dijkstra started at the patient's place.
    Ambulance* findNearestFreeAmbulance(const int* dist) {
        int ids[MAX_AMBULANCES];
        int n = freeAmbulances.getInOrder(ids);
        Ambulance* best = nullptr;
        int bestTime = INFINITE_TIME;
        for (int i = 0; i < n; i++) {
            Ambulance* a = ambulances.find(ids[i]);
            if (a != nullptr && dist[a->currentPlace] < bestTime) {
                bestTime = dist[a->currentPlace];
                best = a;
            }
        }
        return best;
    }

    Hospital* findNearestHospitalWithBed(const int* dist) {
        Hospital* list[MAX_HOSPITALS];
        int n = hospitals.getAll(list, MAX_HOSPITALS);
        Hospital* best = nullptr;
        int bestTime = INFINITE_TIME;
        for (int i = 0; i < n; i++) {
            if (list[i]->hasFreeBed() && dist[list[i]->place] < bestTime) {
                bestTime = dist[list[i]->place];
                best = list[i];
            }
        }
        return best;
    }

    void sendAmbulance(Ambulance* a, const int* path, int length) {
        int firstRoad = (length > 1) ? city.getRoadTime(path[0], path[1]) : 0;
        a->startTrip(path, length, firstRoad);
    }

    // Moves the ambulance one minute along its route.
    // Returns true when it has reached the end of the route.
    bool stepAmbulance(Ambulance* a) {
        if (a->pathIndex >= a->pathLength - 1) return true;
        a->minutesLeft--;
        if (a->minutesLeft <= 0) {
            a->pathIndex++;
            a->currentPlace = a->path[a->pathIndex];
            if (a->pathIndex < a->pathLength - 1)
                a->minutesLeft = a->segmentTime = city.getRoadTime(a->path[a->pathIndex], a->path[a->pathIndex + 1]);
        }
        return a->pathIndex >= a->pathLength - 1;
    }

    // Chooses the nearest hospital with a free bed and drives there.
    // If every hospital is full the ambulance waits and tries again next minute.
    void tryToSendToHospital(Ambulance* a, Case* c) {
        int dist[MAX_PLACES];
        int previous[MAX_PLACES];
        city.shortestPaths(a->currentPlace, dist, previous);

        Hospital* hospital = findNearestHospitalWithBed(dist);
        if (hospital == nullptr) {
            if (a->state != AMB_WAITING_FOR_BED)
                addLog("Ambulance " + to_string(a->id) + " is waiting: no hospital has a free bed");
            a->state = AMB_WAITING_FOR_BED;
            return;
        }

        // The bed is reserved now, so two ambulances never get the same last bed.
        hospital->freeBeds--;
        c->hospitalId = hospital->id;
        c->status = CASE_TO_HOSPITAL;
        a->state = AMB_TO_HOSPITAL;

        int path[MAX_PLACES];
        int length = city.buildPath(previous, a->currentPlace, hospital->place, path);
        sendAmbulance(a, path, length);

        string hospitalName = "Hospital " + to_string(hospital->id) + " (" + city.getName(hospital->place) + ")";
        c->addEvent(clock, "Heading to " + hospitalName);
        addLog("Case " + to_string(c->id) + " is going to " + hospitalName);
    }

    void pickUpPatient(Ambulance* a, Case* c) {
        c->pickupTime = clock;
        c->waitedMinutes = clock - c->callTime;
        c->status = CASE_PICKED_UP;
        c->addEvent(clock, "Picked up by ambulance " + to_string(a->id));
        addLog("Ambulance " + to_string(a->id) + " picked up " + c->patientName);
        tryToSendToHospital(a, c);
    }

    void deliverPatient(Ambulance* a, Case* c) {
        c->status = CASE_DELIVERED;
        c->deliveredTime = clock;
        c->addEvent(clock, "Delivered to hospital " + to_string(c->hospitalId));
        addLog("Case " + to_string(c->id) + " delivered to hospital " + to_string(c->hospitalId));

        a->state = AMB_FREE;
        a->caseId = 0;
        a->pathLength = 0;
        a->pathIndex = 0;
        a->minutesLeft = 0;
        a->segmentTime = 0;
        freeAmbulances.insert(a->id);        // it is available again
    }

    void moveAmbulances() {
        Ambulance* list[MAX_AMBULANCES];
        int n = getAllAmbulances(list);
        for (int i = 0; i < n; i++) {
            Ambulance* a = list[i];
            if (a->state == AMB_FREE) continue;
            Case* c = cases.find(a->caseId);
            if (c == nullptr) continue;

            if (a->state == AMB_TO_PATIENT) {
                if (stepAmbulance(a)) pickUpPatient(a, c);
            } else if (a->state == AMB_TO_HOSPITAL) {
                if (stepAmbulance(a)) deliverPatient(a, c);
            } else if (a->state == AMB_WAITING_FOR_BED) {
                tryToSendToHospital(a, c);
            }
        }
    }

    // Serves the most severe waiting case with the nearest free ambulance.
    // If no ambulance can be sent, the case simply waits for the next tick.
    void dispatchWaitingCases() {
        while (!waitingCases.isEmpty() && !freeAmbulances.isEmpty()) {
            Case* c = nullptr;
            waitingCases.peek(c);

            // One Dijkstra run from the patient gives the time to every ambulance.
            int dist[MAX_PLACES];
            int previous[MAX_PLACES];
            city.shortestPaths(c->place, dist, previous);

            Ambulance* best = findNearestFreeAmbulance(dist);
            if (best == nullptr || dist[best->currentPlace] >= INFINITE_TIME) break;

            waitingCases.pop(c);
            freeAmbulances.remove(best->id);

            c->status = CASE_AMBULANCE_ON_WAY;
            c->ambulanceId = best->id;
            best->state = AMB_TO_PATIENT;
            best->caseId = c->id;

            // The route found from the patient's place goes patient -> ambulance,
            // so we reverse it to get ambulance -> patient.
            int path[MAX_PLACES];
            int length = city.buildPath(previous, c->place, best->currentPlace, path);
            reverseArray(path, length);
            sendAmbulance(best, path, length);

            int travel = dist[best->currentPlace];
            c->addEvent(clock, "Ambulance " + to_string(best->id) + " sent (" + to_string(travel) + " min away)");
            addLog("Ambulance " + to_string(best->id) + " sent to case " + to_string(c->id) +
                   " (severity " + to_string(c->severity) + ", " + to_string(travel) + " min)");
        }
    }

public:
    Dispatcher()
        : cases(101), ambulances(31), hospitals(31), waitingCases(moreUrgent),
          clock(0), nextCaseId(1), logCount(0), totalLogged(0) {}

    Dispatcher(const Dispatcher&) = delete;
    Dispatcher& operator=(const Dispatcher&) = delete;

    // ------------------------------------------------------------------
    // Setting up the world (used by the file manager)
    // ------------------------------------------------------------------
    Graph& getCity() { return city; }

    bool addHospital(int id, int place, int totalBeds, int freeBeds, string& error) {
        if (id <= 0) { error = "hospital ID must be positive"; return false; }
        if (!city.isValidPlace(place)) { error = "unknown place"; return false; }
        if (totalBeds <= 0) { error = "total beds must be positive"; return false; }
        if (freeBeds < 0 || freeBeds > totalBeds) { error = "free beds must be between 0 and total beds"; return false; }
        if (hospitals.size() >= MAX_HOSPITALS) { error = "too many hospitals"; return false; }
        if (hospitals.find(id) != nullptr) {
            error = "duplicate hospital ID";
            return false;
        }
        hospitals.insert(id, new Hospital(id, place, totalBeds, freeBeds));
        return true;
    }

    bool addAmbulance(int id, int stationPlace, string& error) {
        if (id <= 0) { error = "ambulance ID must be positive"; return false; }
        if (!city.isValidPlace(stationPlace)) { error = "unknown place"; return false; }
        if (ambulances.size() >= MAX_AMBULANCES) { error = "too many ambulances"; return false; }
        if (ambulances.find(id) != nullptr) {
            error = "duplicate ambulance ID";
            return false;
        }
        ambulances.insert(id, new Ambulance(id, stationPlace));
        freeAmbulances.insert(id);
        return true;
    }

    // ------------------------------------------------------------------
    // Emergencies
    // ------------------------------------------------------------------
    bool addEmergency(string name, int age, int severity, int place, string& error, bool dispatchNow = true, int* createdId = nullptr) {
        name = trimText(name);
        for (size_t i = 0; i < name.size(); i++)
            if (name[i] == ',') name[i] = ' ';          // commas would break the CSV file

        if (name.empty()) { error = "name cannot be empty"; return false; }
        if (age < 0 || age > 120) { error = "age must be between 0 and 120"; return false; }
        if (severity < 1 || severity > 3) { error = "severity must be 1, 2 or 3"; return false; }
        if (!city.isValidPlace(place)) { error = "unknown place"; return false; }
        if (cases.size() >= MAX_CASES) { error = "case limit reached"; return false; }

        Case* c = new Case(nextCaseId++, name, age, severity, place, clock);
        cases.insert(c->id, c);
        c->addEvent(clock, "Emergency called from " + city.getName(place));
        incomingCalls.enqueue(c);
        addLog("New case " + to_string(c->id) + ": " + name + ", severity " + to_string(severity) +
               " at " + city.getName(place));
        if (createdId != nullptr) *createdId = c->id;
        if (dispatchNow) processDispatches();
        return true;
    }

    void processDispatches() {
        flushIncoming();
        dispatchWaitingCases();
    }

    // Puts a case from the saved file back into the system.
    // status must be CASE_WAITING, CASE_DELIVERED or CASE_CANCELLED.
    bool restoreCase(int id, const string& name, int age, int severity, int place, int status,
                     int callTime, int pickupTime, int deliveredTime, int hospitalId, string& error) {
        if (id <= 0) { error = "case ID must be positive"; return false; }
        if (cases.find(id) != nullptr) { error = "duplicate case ID"; return false; }
        if (trimText(name).empty()) { error = "name cannot be empty"; return false; }
        if (age < 0 || age > 120) { error = "age must be between 0 and 120"; return false; }
        if (severity < 1 || severity > 3) { error = "severity must be 1, 2 or 3"; return false; }
        if (!city.isValidPlace(place)) { error = "unknown place"; return false; }
        if (callTime < 0) { error = "negative time"; return false; }
        if (cases.size() >= MAX_CASES) { error = "case limit reached"; return false; }
        if (status == CASE_DELIVERED && hospitals.find(hospitalId) == nullptr) {
            error = "delivered case has an unknown hospital";
            return false;
        }
        if (status == CASE_DISCHARGED && hospitalId != 0 && hospitals.find(hospitalId) == nullptr) {
            hospitalId = 0;
        }

        Case* c = new Case(id, name, age, severity, place, callTime);
        c->status = status;
        c->pickupTime = pickupTime;
        c->deliveredTime = deliveredTime;
        c->hospitalId = (status == CASE_DELIVERED || status == CASE_DISCHARGED) ? hospitalId : 0;
        c->waitedMinutes = (pickupTime >= 0) ? pickupTime - callTime : clock - callTime;
        if (c->waitedMinutes < 0) c->waitedMinutes = 0;
        c->addEvent(callTime, "Loaded from saved records");
        cases.insert(id, c);

        if (status == CASE_WAITING) waitingCases.push(c);
        if (id >= nextCaseId) nextCaseId = id + 1;
        return true;
    }

    // ------------------------------------------------------------------
    // The simulation: one call = one minute
    // ------------------------------------------------------------------
    void tick() {
        clock++;
        flushIncoming();
        updateWaitingTimes();
        moveAmbulances();
        dispatchWaitingCases();
    }

    // ------------------------------------------------------------------
    // Records: search, sort, update, cancel
    // ------------------------------------------------------------------
    Case* findCase(int id) const { return cases.find(id); }
    Ambulance* findAmbulance(int id) const { return ambulances.find(id); }
    Hospital* findHospital(int id) const { return hospitals.find(id); }

    // Fills 'out' (room for MAX_CASES) with all cases, sorted. Returns how many.
    int getSortedCases(Case** out, int mode) const {
        int n = cases.getAll(out, MAX_CASES);
        if (mode == SORT_BY_SEVERITY) mergeSort<Case*>(out, n, moreUrgent);
        else if (mode == SORT_BY_WAIT) mergeSort<Case*>(out, n, longerWait);
        else mergeSort<Case*>(out, n, lowerId);
        return n;
    }

    int getActiveCases(Case** out, int mode = SORT_BY_SEVERITY) const {
        Case* all[MAX_CASES];
        int total = getSortedCases(all, mode);
        int active = 0;
        for (int i = 0; i < total; i++) {
            if (all[i]->status != CASE_DISCHARGED && all[i]->status != CASE_CANCELLED) {
                out[active++] = all[i];
            }
        }
        return active;
    }

    int getAllAmbulances(Ambulance** out) const {
        int n = ambulances.getAll(out, MAX_AMBULANCES);
        // sort by ID so the list does not jump around on screen
        mergeSort<Ambulance*>(out, n, [](Ambulance* const& a, Ambulance* const& b) { return a->id < b->id; });
        return n;
    }

    int getAllHospitals(Hospital** out) const {
        int n = hospitals.getAll(out, MAX_HOSPITALS);
        mergeSort<Hospital*>(out, n, [](Hospital* const& a, Hospital* const& b) { return a->id < b->id; });
        return n;
    }

    // Moves a patient/case out of the active queue/hospital bed into permanent records
    // (DISCHARGED if admitted, CANCELLED if not yet admitted), freeing any occupied bed
    // and releasing any assigned ambulance.
    bool removeCase(int id, bool& freedBed, int& freedHospitalId, string& error) {
        flushIncoming();
        freedBed = false;
        freedHospitalId = 0;

        Case* c = cases.find(id);
        if (c == nullptr) { error = "no case with that ID"; return false; }
        if (c->status == CASE_DISCHARGED || c->status == CASE_CANCELLED) {
            error = "patient is already discharged/cancelled in records";
            return false;
        }

        if (c->status == CASE_WAITING) {
            for (int i = 0; i < waitingCases.size(); i++) {
                if (waitingCases.at(i) == c) {
                    waitingCases.removeAt(i);
                    break;
                }
            }
        }

        if (c->ambulanceId != 0) {
            Ambulance* a = ambulances.find(c->ambulanceId);
            if (a != nullptr && a->caseId == c->id) {
                a->state = AMB_FREE;
                a->caseId = 0;
                a->pathLength = 0;
                a->pathIndex = 0;
                a->minutesLeft = 0;
                a->segmentTime = 0;
                freeAmbulances.insert(a->id);
            }
            c->ambulanceId = 0;
        }

        bool wasDelivered = (c->status == CASE_DELIVERED);
        if ((wasDelivered || c->status == CASE_TO_HOSPITAL) && c->hospitalId != 0) {
            Hospital* h = hospitals.find(c->hospitalId);
            if (h != nullptr && h->freeBeds < h->totalBeds) {
                h->freeBeds++;
                freedBed = true;
                freedHospitalId = h->id;
            }
        }

        if (wasDelivered) {
            c->status = CASE_DISCHARGED;
            c->addEvent(clock, "Discharged from hospital " + to_string(c->hospitalId));
            addLog("Discharged #" + to_string(id) + " (" + c->patientName + "), freed bed at H" + to_string(freedHospitalId));
        } else {
            c->status = CASE_CANCELLED;
            c->hospitalId = 0;
            c->addEvent(clock, "Removed from active list");
            addLog("Removed #" + to_string(id) + " (" + c->patientName + ") to records");
        }

        if (freedBed) {
            Ambulance* ambList[MAX_AMBULANCES];
            int ambN = getAllAmbulances(ambList);
            for (int i = 0; i < ambN; i++) {
                if (ambList[i]->state == AMB_WAITING_FOR_BED) {
                    Case* wc = cases.find(ambList[i]->caseId);
                    if (wc != nullptr) tryToSendToHospital(ambList[i], wc);
                }
            }
        }

        dispatchWaitingCases();
        return true;
    }

    // Only a case that is still waiting can be cancelled.
    bool cancelCase(int id, string& error) {
        flushIncoming();
        Case* c = cases.find(id);
        if (c == nullptr) { error = "no case with that ID"; return false; }
        if (c->status != CASE_WAITING) { error = "only a waiting case can be cancelled"; return false; }

        for (int i = 0; i < waitingCases.size(); i++) {
            if (waitingCases.at(i) == c) {
                waitingCases.removeAt(i);
                break;
            }
        }
        c->status = CASE_CANCELLED;
        c->addEvent(clock, "Cancelled");
        addLog("Case " + to_string(id) + " cancelled");
        return true;
    }

    // Changes name, age and severity. Severity can only change while waiting,
    // because the heap must be re-ordered.
    bool updateCase(int id, string name, int age, int severity, string& error) {
        flushIncoming();
        Case* c = cases.find(id);
        if (c == nullptr) { error = "no case with that ID"; return false; }

        name = trimText(name);
        for (size_t i = 0; i < name.size(); i++)
            if (name[i] == ',') name[i] = ' ';
        if (name.empty()) { error = "name cannot be empty"; return false; }
        if (age < 0 || age > 120) { error = "age must be between 0 and 120"; return false; }
        if (severity < 1 || severity > 3) { error = "severity must be 1, 2 or 3"; return false; }

        if (severity != c->severity) {
            if (c->status != CASE_WAITING) { error = "severity can only change while the case is waiting"; return false; }
            for (int i = 0; i < waitingCases.size(); i++) {
                if (waitingCases.at(i) == c) {
                    waitingCases.removeAt(i);       // take it out ...
                    break;
                }
            }
            c->severity = severity;
            waitingCases.push(c);                   // ... and put it back in the right place
        }
        c->patientName = name;
        c->age = age;
        c->addEvent(clock, "Details updated");
        addLog("Case " + to_string(id) + " updated");
        return true;
    }

    // ------------------------------------------------------------------
    // Statistics and information for the screen
    // ------------------------------------------------------------------
    double averageResponseTime() const {
        Case* list[MAX_CASES];
        int n = cases.getAll(list, MAX_CASES);
        int total = 0, counted = 0;
        for (int i = 0; i < n; i++) {
            if (list[i]->pickupTime >= 0) {
                total += list[i]->responseTime();
                counted++;
            }
        }
        return counted == 0 ? 0.0 : (double)total / counted;
    }

    int getClock() const { return clock; }
    void setClock(int minutes) { clock = minutes; }
    int getWaitingCount() const { return waitingCases.size() + incomingCalls.size(); }
    int getFreeAmbulanceCount() const { return freeAmbulances.size(); }
    int getAmbulanceCount() const { return ambulances.size(); }
    int getCaseCount() const { return cases.size(); }

    int getLogCount() const { return logCount; }
    const string& getLogLine(int i) const { return eventLog[i]; }
    int getTotalLogged() const { return totalLogged; }
};

// FileManager.h
// Reads and writes the text/CSV files. Bad lines are rejected with a message
// (collected in 'messages') instead of crashing the program.
//
//   map.txt          PLACE name x y   /   ROAD placeA placeB minutes
//   hospitals.csv    id,place,totalBeds,freeBeds
//   ambulances.csv   id,stationPlace
//   cases_log.csv    clock,<minute>   then   id,name,age,severity,place,status,callTime,pickupTime,deliveredTime,hospitalId
//   demo_cases.txt   name,age,severity,place

class FileManager {
private:
    string folder;
    string messages;

    void note(const string& text) { messages += text + "\n"; }

    string where(const string& file, int lineNumber) {
        return file + " line " + to_string(lineNumber) + ": ";
    }

    bool isSkippableLine(const string& line) {
        return line.empty() || line[0] == '#';
    }

public:
    FileManager(const string& folderPath) : folder(folderPath) {}

    string getMessages() const { return messages; }
    void clearMessages() { messages = ""; }

    // ------------------------------------------------------------------
    // LOADING
    // ------------------------------------------------------------------
    bool loadMap(Dispatcher& dispatcher) {
        ifstream file(folder + "map.txt");
        if (!file) { note("map.txt not found"); return false; }

        Graph& city = dispatcher.getCity();
        string line;
        int lineNumber = 0;
        while (getline(file, line)) {
            lineNumber++;
            line = trimText(line);
            if (isSkippableLine(line)) continue;

            istringstream words(line);
            string kind;
            words >> kind;

            if (kind == "PLACE") {
                string name, extra;
                int x, y;
                if (!(words >> name >> x >> y) || (words >> extra)) {
                    note(where("map.txt", lineNumber) + "PLACE needs: name x y");
                } else if (city.addPlace(name, x, y) == -1) {
                    note(where("map.txt", lineNumber) + "duplicate place name or map is full");
                }
            } else if (kind == "ROAD") {
                string nameA, nameB, extra;
                int minutes;
                if (!(words >> nameA >> nameB >> minutes) || (words >> extra)) {
                    note(where("map.txt", lineNumber) + "ROAD needs: placeA placeB minutes");
                    continue;
                }
                int a = city.findPlace(nameA);
                int b = city.findPlace(nameB);
                if (a == -1 || b == -1) note(where("map.txt", lineNumber) + "unknown place in road");
                else if (minutes <= 0) note(where("map.txt", lineNumber) + "road time must be positive");
                else if (!city.addRoad(a, b, minutes)) note(where("map.txt", lineNumber) + "duplicate road or road to itself");
            } else {
                note(where("map.txt", lineNumber) + "unknown keyword '" + kind + "'");
            }
        }
        if (city.getPlaceCount() == 0) {
            note("map.txt has no valid places");
            return false;
        }
        return true;
    }

    bool loadHospitals(Dispatcher& dispatcher) {
        ifstream file(folder + "hospitals.csv");
        if (!file) { note("hospitals.csv not found"); return false; }

        string line;
        int lineNumber = 0;
        while (getline(file, line)) {
            lineNumber++;
            line = trimText(line);
            if (isSkippableLine(line)) continue;

            string parts[4];
            if (splitLine(line, ',', parts, 4) != 4) {
                note(where("hospitals.csv", lineNumber) + "expected 4 fields");
                continue;
            }
            int id, totalBeds, freeBeds;
            int place = dispatcher.getCity().findPlace(parts[1]);
            if (!textToInt(parts[0], id) || !textToInt(parts[2], totalBeds) || !textToInt(parts[3], freeBeds)) {
                note(where("hospitals.csv", lineNumber) + "a number field is not a number");
                continue;
            }
            string error;
            if (!dispatcher.addHospital(id, place, totalBeds, freeBeds, error))
                note(where("hospitals.csv", lineNumber) + error);
        }
        return true;
    }

    bool loadAmbulances(Dispatcher& dispatcher) {
        ifstream file(folder + "ambulances.csv");
        if (!file) { note("ambulances.csv not found"); return false; }

        string line;
        int lineNumber = 0;
        while (getline(file, line)) {
            lineNumber++;
            line = trimText(line);
            if (isSkippableLine(line)) continue;

            string parts[2];
            if (splitLine(line, ',', parts, 2) != 2) {
                note(where("ambulances.csv", lineNumber) + "expected 2 fields");
                continue;
            }
            int id;
            int place = dispatcher.getCity().findPlace(parts[1]);
            if (!textToInt(parts[0], id)) {
                note(where("ambulances.csv", lineNumber) + "ID is not a number");
                continue;
            }
            string error;
            if (!dispatcher.addAmbulance(id, place, error))
                note(where("ambulances.csv", lineNumber) + error);
        }
        return true;
    }

    // The case log is optional: on the very first run it does not exist yet.
    bool loadCases(Dispatcher& dispatcher) {
        ifstream file(folder + "cases_log.csv");
        if (!file) { note("cases_log.csv not found (starting with no records)"); return false; }

        string line;
        int lineNumber = 0;
        while (getline(file, line)) {
            lineNumber++;
            line = trimText(line);
            if (isSkippableLine(line)) continue;

            string parts[10];
            int fieldCount = splitLine(line, ',', parts, 10);

            if (parts[0] == "clock") {
                int minutes;
                if (fieldCount == 2 && textToInt(parts[1], minutes) && minutes >= 0) dispatcher.setClock(minutes);
                else note(where("cases_log.csv", lineNumber) + "bad clock line");
                continue;
            }
            if (fieldCount != 10) {
                note(where("cases_log.csv", lineNumber) + "expected 10 fields");
                continue;
            }

            int id, age, severity, callTime, pickupTime, deliveredTime, hospitalId;
            if (!textToInt(parts[0], id) || !textToInt(parts[2], age) || !textToInt(parts[3], severity) ||
                !textToInt(parts[6], callTime) || !textToInt(parts[7], pickupTime) ||
                !textToInt(parts[8], deliveredTime) || !textToInt(parts[9], hospitalId)) {
                note(where("cases_log.csv", lineNumber) + "a number field is not a number");
                continue;
            }

            int status;
            if (parts[5] == "WAITING") status = CASE_WAITING;
            else if (parts[5] == "DELIVERED") status = CASE_DELIVERED;
            else if (parts[5] == "DISCHARGED") status = CASE_DISCHARGED;
            else if (parts[5] == "CANCELLED") status = CASE_CANCELLED;
            else { note(where("cases_log.csv", lineNumber) + "unknown status"); continue; }

            int place = dispatcher.getCity().findPlace(parts[4]);
            string error;
            if (!dispatcher.restoreCase(id, parts[1], age, severity, place, status,
                                        callTime, pickupTime, deliveredTime, hospitalId, error))
                note(where("cases_log.csv", lineNumber) + error);
        }
        return true;
    }

    // Loads map, hospitals, ambulances and case records. Returns false if one
    // of the three essential files is missing.
    bool loadAll(Dispatcher& dispatcher) {
        messages = "";
        bool ok = loadMap(dispatcher);
        if (ok) ok = loadHospitals(dispatcher) && ok;
        if (ok) ok = loadAmbulances(dispatcher) && ok;
        if (ok) loadCases(dispatcher);
        if (ok) dispatcher.processDispatches();
        return ok;
    }

    // Reads demo_cases.txt and adds every valid line as a new emergency.
    int loadDemoCases(Dispatcher& dispatcher) {
        ifstream file(folder + "demo_cases.txt");
        if (!file) { note("demo_cases.txt not found"); return 0; }

        string line;
        int lineNumber = 0;
        int added = 0;
        while (getline(file, line)) {
            lineNumber++;
            line = trimText(line);
            if (isSkippableLine(line)) continue;

            string parts[4];
            if (splitLine(line, ',', parts, 4) != 4) {
                note(where("demo_cases.txt", lineNumber) + "expected 4 fields");
                continue;
            }
            int age, severity;
            if (!textToInt(parts[1], age) || !textToInt(parts[2], severity)) {
                note(where("demo_cases.txt", lineNumber) + "age or severity is not a number");
                continue;
            }
            int place = dispatcher.getCity().findPlace(parts[3]);
            string error;
            if (dispatcher.addEmergency(parts[0], age, severity, place, error, false)) added++;
            else note(where("demo_cases.txt", lineNumber) + error);
        }
        dispatcher.processDispatches();
        return added;
    }

    // ------------------------------------------------------------------
    // SAVING
    // ------------------------------------------------------------------
    bool saveMap(Dispatcher& dispatcher) {
        ofstream file(folder + "map.txt");
        if (!file) { note("could not write map.txt (does the data folder exist?)"); return false; }

        Graph& city = dispatcher.getCity();
        file << "# PLACE name x y   |   ROAD placeA placeB minutes\n";
        for (int p = 0; p < city.getPlaceCount(); p++)
            file << "PLACE " << city.getName(p) << " " << city.getX(p) << " " << city.getY(p) << "\n";

        for (int a = 0; a < city.getPlaceCount(); a++) {
            int neighbours[MAX_PLACES], minutes[MAX_PLACES];
            int n = city.getNeighbours(a, neighbours, minutes);
            for (int k = 0; k < n; k++) {
                if (neighbours[k] > a)    // write each two-way road only once
                    file << "ROAD " << city.getName(a) << " " << city.getName(neighbours[k]) << " " << minutes[k] << "\n";
            }
        }
        return true;
    }

    bool saveHospitals(Dispatcher& dispatcher) {
        ofstream file(folder + "hospitals.csv");
        if (!file) { note("could not write hospitals.csv"); return false; }

        // A case still driving to a hospital will be re-dispatched after loading,
        // so the bed that was reserved for it is given back in the saved file.
        Case* cases[MAX_CASES];
        int caseCount = dispatcher.getSortedCases(cases, SORT_BY_ID);

        Hospital* list[MAX_HOSPITALS];
        int n = dispatcher.getAllHospitals(list);
        file << "# id,place,totalBeds,freeBeds\n";
        for (int i = 0; i < n; i++) {
            int freeBeds = list[i]->freeBeds;
            for (int c = 0; c < caseCount; c++)
                if (cases[c]->status == CASE_TO_HOSPITAL && cases[c]->hospitalId == list[i]->id) freeBeds++;
            file << list[i]->id << "," << dispatcher.getCity().getName(list[i]->place) << ","
                 << list[i]->totalBeds << "," << freeBeds << "\n";
        }
        return true;
    }

    bool saveAmbulances(Dispatcher& dispatcher) {
        ofstream file(folder + "ambulances.csv");
        if (!file) { note("could not write ambulances.csv"); return false; }

        Ambulance* list[MAX_AMBULANCES];
        int n = dispatcher.getAllAmbulances(list);
        file << "# id,stationPlace\n";
        for (int i = 0; i < n; i++)
            file << list[i]->id << "," << dispatcher.getCity().getName(list[i]->stationPlace) << "\n";
        return true;
    }

    bool saveCases(Dispatcher& dispatcher) {
        ofstream file(folder + "cases_log.csv");
        if (!file) { note("could not write cases_log.csv"); return false; }

        Case* list[MAX_CASES];
        int n = dispatcher.getSortedCases(list, SORT_BY_ID);
        file << "# id,name,age,severity,place,status,callTime,pickupTime,deliveredTime,hospitalId\n";
        file << "clock," << dispatcher.getClock() << "\n";
        for (int i = 0; i < n; i++) {
            Case* c = list[i];
            string status;
            int pickupTime = c->pickupTime;
            int deliveredTime = c->deliveredTime;
            int hospitalId = c->hospitalId;

            if (c->status == CASE_DELIVERED) status = "DELIVERED";
            else if (c->status == CASE_DISCHARGED) status = "DISCHARGED";
            else if (c->status == CASE_CANCELLED) status = "CANCELLED";
            else {                       // still in progress: save as waiting, it will be sent again
                status = "WAITING";
                pickupTime = -1;
                deliveredTime = -1;
                hospitalId = 0;
            }
            file << c->id << "," << c->patientName << "," << c->age << "," << c->severity << ","
                 << dispatcher.getCity().getName(c->place) << "," << status << "," << c->callTime << ","
                 << pickupTime << "," << deliveredTime << "," << hospitalId << "\n";
        }
        return true;
    }

    bool saveAll(Dispatcher& dispatcher) {
        messages = "";
        bool ok = saveMap(dispatcher);
        ok = saveHospitals(dispatcher) && ok;
        ok = saveAmbulances(dispatcher) && ok;
        ok = saveCases(dispatcher) && ok;
        return ok;
    }
};


const int WINDOW_W = 1200;
const int WINDOW_H = 790;
const int MAP_W = 800;
const int MAP_H = 600;
const float PANEL_X = 815;
const int CASE_ROWS = 8;
const int CASE_ROW_Y = 106;
const int CASE_ROW_HEIGHT = 26;
const float BASE_SECONDS_PER_MINUTE = 1.0f;

// ---------------------------------------------------------------------
// A simple clickable button with hover and custom color support
// ---------------------------------------------------------------------
class Button {
private:
    sf::RectangleShape box;
    sf::Text label;
    sf::Color baseColor;
    sf::Color hoverColor;
    sf::Color borderColor;
    bool hovered;

    void refreshAppearance() {
        box.setFillColor(hovered ? hoverColor : baseColor);
        box.setOutlineColor(hovered ? sf::Color::White : borderColor);
        box.setOutlineThickness(hovered ? 2.0f : 1.0f);
    }

public:
    Button(const string& text, float x, float y, float w, float h, const sf::Font& font, unsigned int fontSize = 14)
        : label(font, "", fontSize),
          baseColor(50, 90, 150), hoverColor(75, 125, 200), borderColor(130, 170, 220), hovered(false) {
        box.setPosition({x, y});
        box.setSize({w, h});
        label.setFillColor(sf::Color::White);
        refreshAppearance();
        setText(text);
    }

    void setColors(sf::Color normal, sf::Color hover, sf::Color border) {
        baseColor = normal;
        hoverColor = hover;
        borderColor = border;
        refreshAppearance();
    }

    void setHovered(bool isHovered) {
        if (hovered != isHovered) {
            hovered = isHovered;
            refreshAppearance();
        }
    }

    void setText(const string& text) {
        label.setString(text);
        sf::FloatRect bounds = label.getLocalBounds();
        sf::Vector2f pos = box.getPosition();
        sf::Vector2f size = box.getSize();
        label.setPosition({pos.x + (size.x - bounds.size.x) / 2 - bounds.position.x,
                           pos.y + (size.y - bounds.size.y) / 2 - bounds.position.y});
    }

    bool contains(float x, float y) const { return box.getGlobalBounds().contains({x, y}); }

    void draw(sf::RenderWindow& window) {
        window.draw(box);
        window.draw(label);
    }
};

enum ButtonId { BTN_START, BTN_ADD, BTN_DEMO, BTN_REMOVE, BTN_RECORDS, BTN_SPEED, BUTTON_COUNT };
enum ScreenMode { MODE_BROWSE, MODE_ADD_FORM, MODE_RECORDS };

// ---------------------------------------------------------------------
// The application
// ---------------------------------------------------------------------
class PulsePathApp {
private:
    sf::RenderWindow window;
    sf::View view;
    sf::Font font;
    Dispatcher* engine;
    FileManager files;
    Button* buttons[BUTTON_COUNT];

    bool running;              // is the simulation running?
    int speedIndex;            // 0 = 1x, 1 = 2x, 2 = 4x
    sf::Clock tickClock;
    sf::Clock pulseClock;
    int selectedPlace;         // -1 = none
    int hoveredPlace;          // -1 = none
    int selectedCase;          // 0 = none
    int hoveredCaseRow;        // -1 = none
    int hoveredRemoveRow;      // -1 = none
    int caseScroll;
    int recordsScroll;
    string statusLine;

    // modal form (add / edit)
    int mode;
    string formTitle;
    string formLabels[2];
    string formValues[2];
    int formFieldCount;
    int activeField;
    int formPlace;
    int formSeverity;          // 0 = Auto (Add only), 1..3 = explicit
    sf::Vector2f mousePos;

    void autoSave() {
        files.saveAll(*engine);
    }

    float secondsPerMinute() const {
        if (speedIndex == 1) return BASE_SECONDS_PER_MINUTE * 0.5f;
        if (speedIndex == 2) return BASE_SECONDS_PER_MINUTE * 0.25f;
        return BASE_SECONDS_PER_MINUTE;
    }

    string speedLabel() const {
        if (speedIndex == 1) return "Speed 2x";
        if (speedIndex == 2) return "Speed 4x";
        return "Speed 1x";
    }

    static int determineSeverity(int age) {
        if (age >= 65 || age <= 5) return 3;
        if (age >= 40) return 2;
        return 1;
    }

    static string severityLabel(int severity) {
        if (severity == 3) return "High";
        if (severity == 2) return "Medium";
        return "Low";
    }

    static sf::VideoMode chooseInitialVideoMode() {
        sf::VideoMode desktop = sf::VideoMode::getDesktopMode();
        unsigned int maxW = (desktop.size.x * 92) / 100;
        unsigned int maxH = (desktop.size.y * 88) / 100;
        unsigned int w = (unsigned int)WINDOW_W;
        unsigned int h = (unsigned int)WINDOW_H;
        if (w > maxW || h > maxH) {
            float scaleW = (float)maxW / (float)WINDOW_W;
            float scaleH = (float)maxH / (float)WINDOW_H;
            float s = (scaleW < scaleH) ? scaleW : scaleH;
            w = (unsigned int)((float)WINDOW_W * s);
            h = (unsigned int)((float)WINDOW_H * s);
        }
        return sf::VideoMode({w, h});
    }

    void updateView(unsigned int winW, unsigned int winH) {
        if (winW == 0 || winH == 0) return;
        float windowRatio = (float)winW / (float)winH;
        float viewRatio = (float)WINDOW_W / (float)WINDOW_H;
        float sizeX = 1.0f, sizeY = 1.0f, posX = 0.0f, posY = 0.0f;
        if (windowRatio > viewRatio) {
            sizeX = viewRatio / windowRatio;
            posX = (1.0f - sizeX) * 0.5f;
        } else {
            sizeY = windowRatio / viewRatio;
            posY = (1.0f - sizeY) * 0.5f;
        }
        view.setSize({(float)WINDOW_W, (float)WINDOW_H});
        view.setCenter({(float)WINDOW_W * 0.5f, (float)WINDOW_H * 0.5f});
        view.setViewport(sf::FloatRect({posX, posY}, {sizeX, sizeY}));
        window.setView(view);
    }

    // ---------- small drawing helpers ----------
    void drawText(const string& text, float x, float y, unsigned int size, sf::Color color) {
        sf::Text t(font, text, size);
        t.setFillColor(color);
        t.setPosition({x, y});
        window.draw(t);
    }

    void drawThickLine(sf::Vector2f a, sf::Vector2f b, float thickness, sf::Color color) {
        float dx = b.x - a.x;
        float dy = b.y - a.y;
        float len = sqrt(dx * dx + dy * dy);
        if (len < 0.5f) return;
        sf::RectangleShape seg(sf::Vector2f(len, thickness));
        seg.setOrigin({0.0f, thickness * 0.5f});
        seg.setPosition(a);
        seg.setRotation(sf::radians(atan2(dy, dx)));
        seg.setFillColor(color);
        window.draw(seg);
    }

    static sf::Color severityColor(int severity) {
        if (severity == 3) return sf::Color(235, 65, 65);
        if (severity == 2) return sf::Color(245, 160, 45);
        return sf::Color(235, 215, 65);
    }

    sf::Vector2f placePosition(int place) {
        Graph& city = engine->getCity();
        return sf::Vector2f(10.0f + (float)city.getX(place), 10.0f + (float)city.getY(place));
    }

    void startSimulationIfPaused() {
        if (!running) {
            running = true;
            buttons[BTN_START]->setText("Pause");
            buttons[BTN_START]->setColors(sf::Color(180, 115, 35), sf::Color(215, 140, 45), sf::Color(250, 190, 95));
            tickClock.restart();
        }
    }

    void drawHospitalIcon(sf::Vector2f pos, Hospital* h) {
        sf::RectangleShape card(sf::Vector2f(22.0f, 22.0f));
        card.setOrigin({11.0f, 11.0f});
        card.setPosition(pos);
        card.setFillColor(sf::Color(248, 248, 252));
        card.setOutlineThickness(2.0f);
        card.setOutlineColor(sf::Color(220, 45, 55));
        window.draw(card);

        sf::RectangleShape hBar(sf::Vector2f(12.0f, 4.0f));
        hBar.setOrigin({6.0f, 2.0f});
        hBar.setPosition(pos);
        hBar.setFillColor(sf::Color(220, 45, 55));
        window.draw(hBar);

        sf::RectangleShape vBar(sf::Vector2f(4.0f, 12.0f));
        vBar.setOrigin({2.0f, 6.0f});
        vBar.setPosition(pos);
        vBar.setFillColor(sf::Color(220, 45, 55));
        window.draw(vBar);

        sf::Color bedColor = h->freeBeds == 0 ? sf::Color(255, 95, 95)
                             : (h->freeBeds <= 3 ? sf::Color(255, 190, 80) : sf::Color(120, 235, 160));
        drawText("H" + to_string(h->id) + " " + to_string(h->freeBeds) + "/" + to_string(h->totalBeds),
                 pos.x - 24.0f, pos.y - 28.0f, 11, bedColor);
    }

    void drawAmbulanceIcon(sf::Vector2f pos, Ambulance* a, bool facingRight, bool highlighted) {
        float dir = facingRight ? 1.0f : -1.0f;

        sf::Color trimColor(70, 210, 120);
        if (a->state == AMB_TO_PATIENT) trimColor = sf::Color(70, 175, 255);
        else if (a->state == AMB_TO_HOSPITAL) trimColor = sf::Color(200, 100, 255);
        else if (a->state == AMB_WAITING_FOR_BED) trimColor = sf::Color(245, 175, 55);

        // Shadow / highlight halo
        sf::RectangleShape halo(sf::Vector2f(30.0f, 18.0f));
        halo.setOrigin({15.0f, 9.0f});
        halo.setPosition({pos.x, pos.y});
        halo.setFillColor(highlighted ? sf::Color(255, 255, 255, 55) : sf::Color(0, 0, 0, 90));
        window.draw(halo);

        // Main ambulance box (rear) + cab (front)
        sf::RectangleShape body(sf::Vector2f(18.0f, 12.0f));
        body.setOrigin({9.0f, 6.0f});
        body.setPosition({pos.x - dir * 3.0f, pos.y});
        body.setFillColor(sf::Color(242, 246, 252));
        body.setOutlineThickness(1.5f);
        body.setOutlineColor(highlighted ? sf::Color::White : trimColor);
        window.draw(body);

        sf::RectangleShape cab(sf::Vector2f(7.0f, 9.0f));
        cab.setOrigin({3.5f, 4.5f});
        cab.setPosition({pos.x + dir * 9.0f, pos.y + 1.5f});
        cab.setFillColor(sf::Color(225, 232, 245));
        cab.setOutlineThickness(1.5f);
        cab.setOutlineColor(highlighted ? sf::Color::White : trimColor);
        window.draw(cab);

        // Windshield
        sf::RectangleShape glass(sf::Vector2f(4.0f, 4.0f));
        glass.setOrigin({2.0f, 2.0f});
        glass.setPosition({pos.x + dir * 10.0f, pos.y});
        glass.setFillColor(sf::Color(50, 95, 155));
        window.draw(glass);

        // Red cross on side
        sf::RectangleShape ch(sf::Vector2f(6.0f, 2.0f));
        ch.setOrigin({3.0f, 1.0f});
        ch.setPosition({pos.x - dir * 3.0f, pos.y});
        ch.setFillColor(sf::Color(220, 40, 50));
        window.draw(ch);

        sf::RectangleShape cv(sf::Vector2f(2.0f, 6.0f));
        cv.setOrigin({1.0f, 3.0f});
        cv.setPosition({pos.x - dir * 3.0f, pos.y});
        cv.setFillColor(sf::Color(220, 40, 50));
        window.draw(cv);

        // Wheels
        for (float wx : {-7.0f, 7.0f}) {
            sf::CircleShape wheel(2.4f);
            wheel.setOrigin({2.4f, 2.4f});
            wheel.setPosition({pos.x + wx, pos.y + 6.5f});
            wheel.setFillColor(sf::Color(25, 28, 35));
            wheel.setOutlineThickness(0.8f);
            wheel.setOutlineColor(sf::Color(160, 170, 185));
            window.draw(wheel);
        }

        // Roof beacon (flashes red/blue when moving)
        sf::CircleShape siren(2.5f);
        siren.setOrigin({2.5f, 2.5f});
        siren.setPosition({pos.x + dir * 1.0f, pos.y - 7.5f});
        if (a->isMoving()) {
            bool blink = ((int)(pulseClock.getElapsedTime().asMilliseconds() / 220) % 2) == 0;
            siren.setFillColor(blink ? sf::Color(255, 60, 70) : sf::Color(70, 180, 255));
        } else {
            siren.setFillColor(trimColor);
        }
        window.draw(siren);

        // Label badge
        drawText("A" + to_string(a->id), pos.x - 8.0f, pos.y + 9.0f, 10, sf::Color::White);
    }

    // ---------- drawing the map ----------
    void drawMap(float tickFraction) {
        Graph& city = engine->getCity();

        sf::RectangleShape background(sf::Vector2f((float)MAP_W, (float)MAP_H + 10));
        background.setFillColor(sf::Color(24, 30, 42));
        window.draw(background);

        // Roads (each two-way road is drawn once) with travel time
        for (int a = 0; a < city.getPlaceCount(); a++) {
            int neighbours[MAX_PLACES], minutes[MAX_PLACES];
            int n = city.getNeighbours(a, neighbours, minutes);
            for (int k = 0; k < n; k++) {
                int b = neighbours[k];
                if (b < a) continue;
                sf::Vector2f p1 = placePosition(a), p2 = placePosition(b);
                drawThickLine(p1, p2, 1.5f, sf::Color(70, 82, 104));
                drawText(to_string(minutes[k]), (p1.x + p2.x) / 2 - 4, (p1.y + p2.y) / 2 - 7, 11, sf::Color(135, 148, 170));
            }
        }

        // Active ambulance routes (drawn over base roads, under nodes/icons)
        Ambulance* ambulances[MAX_AMBULANCES];
        int ambulanceCount = engine->getAllAmbulances(ambulances);
        for (int i = 0; i < ambulanceCount; i++) {
            Ambulance* a = ambulances[i];
            if (!a->isMoving() || a->pathLength < 2) continue;

            bool isSelected = (a->caseId != 0 && a->caseId == selectedCase);
            sf::Color routeColor = (a->state == AMB_TO_PATIENT)
                ? sf::Color(65, 180, 255, isSelected ? 245 : 175)
                : sf::Color(200, 100, 255, isSelected ? 245 : 175);
            float thickness = isSelected ? 5.0f : 3.0f;

            sf::Vector2f currPos = placePosition(a->currentPlace);
            sf::Vector2f nextPos = placePosition(a->path[a->pathIndex + 1]);
            float f = a->progressOnRoad(running ? tickFraction : 0.0f);
            sf::Vector2f ambPos = currPos + (nextPos - currPos) * f;

            drawThickLine(ambPos, nextPos, thickness, routeColor);
            for (int k = a->pathIndex + 1; k < a->pathLength - 1; k++) {
                sf::Vector2f u = placePosition(a->path[k]);
                sf::Vector2f v = placePosition(a->path[k + 1]);
                drawThickLine(u, v, thickness, routeColor);
                sf::CircleShape wp(3.5f);
                wp.setOrigin({3.5f, 3.5f});
                wp.setPosition(u);
                wp.setFillColor(routeColor);
                window.draw(wp);
            }

            // Target destination beacon
            sf::Vector2f targetPos = placePosition(a->path[a->pathLength - 1]);
            sf::CircleShape ring(12.0f);
            ring.setOrigin({12.0f, 12.0f});
            ring.setPosition(targetPos);
            ring.setFillColor(sf::Color::Transparent);
            ring.setOutlineThickness(2.0f);
            ring.setOutlineColor(routeColor);
            window.draw(ring);
        }

        // Places
        for (int p = 0; p < city.getPlaceCount(); p++) {
            sf::Vector2f pos = placePosition(p);
            if (p == hoveredPlace && p != selectedPlace) {
                sf::CircleShape hoverRing(12.0f);
                hoverRing.setOrigin({12.0f, 12.0f});
                hoverRing.setPosition(pos);
                hoverRing.setFillColor(sf::Color(100, 190, 255, 45));
                hoverRing.setOutlineThickness(1.5f);
                hoverRing.setOutlineColor(sf::Color(120, 200, 255));
                window.draw(hoverRing);
            }
            sf::CircleShape dot(6);
            dot.setOrigin({6, 6});
            dot.setPosition(pos);
            dot.setFillColor(p == selectedPlace ? sf::Color(90, 230, 130) : sf::Color(200, 208, 222));
            if (p == selectedPlace) {
                dot.setOutlineThickness(3);
                dot.setOutlineColor(sf::Color(255, 255, 255));
            }
            window.draw(dot);
            drawText(city.getName(p), pos.x - 28, pos.y + 8, 11,
                     (p == selectedPlace || p == hoveredPlace) ? sf::Color::White : sf::Color(180, 190, 205));
        }

        // Hospitals
        Hospital* hospitals[MAX_HOSPITALS];
        int hospitalCount = engine->getAllHospitals(hospitals);
        for (int i = 0; i < hospitalCount; i++) {
            drawHospitalIcon(placePosition(hospitals[i]->place), hospitals[i]);
        }

        // Patients waiting or awaiting pickup
        Case* cases[MAX_CASES];
        int caseCount = engine->getSortedCases(cases, SORT_BY_ID);
        for (int i = 0; i < caseCount; i++) {
            Case* c = cases[i];
            if (c->status != CASE_WAITING && c->status != CASE_AMBULANCE_ON_WAY) continue;
            sf::Vector2f pos = placePosition(c->place);
            sf::CircleShape marker(6);
            marker.setOrigin({6, 6});
            marker.setPosition({pos.x + 14 + (float)(c->id % 4) * 12.0f, pos.y - 12});
            marker.setFillColor(severityColor(c->severity));
            marker.setOutlineThickness(c->id == selectedCase ? 2.5f : 1.0f);
            marker.setOutlineColor(c->id == selectedCase ? sf::Color::White : sf::Color(20, 20, 25));
            window.draw(marker);
            drawText("S" + to_string(c->severity), pos.x + 10 + (float)(c->id % 4) * 12.0f, pos.y - 26, 9, severityColor(c->severity));
        }

        // Ambulances (parked neatly below hospital when free, moving smoothly along routes when dispatched)
        for (int i = 0; i < ambulanceCount; i++) {
            Ambulance* a = ambulances[i];
            sf::Vector2f pos = placePosition(a->currentPlace);
            bool facingRight = true;
            if (a->isMoving()) {
                sf::Vector2f next = placePosition(a->path[a->pathIndex + 1]);
                float f = a->progressOnRoad(running ? tickFraction : 0.0f);
                pos = pos + (next - pos) * f;
                facingRight = (next.x >= placePosition(a->currentPlace).x);
            } else {
                int slot = 0;
                int samePlaceCount = 0;
                for (int j = 0; j < ambulanceCount; j++) {
                    if (!ambulances[j]->isMoving() && ambulances[j]->currentPlace == a->currentPlace) {
                        if (j < i) slot++;
                        samePlaceCount++;
                    }
                }
                float xOffset = ((float)slot - (float)(samePlaceCount - 1) * 0.5f) * 28.0f;
                pos += sf::Vector2f(xOffset, 24.0f);
            }
            bool highlighted = (a->caseId != 0 && a->caseId == selectedCase);
            drawAmbulanceIcon(pos, a, facingRight, highlighted);
        }

        // Compact Map Legend + Hover Hint
        sf::RectangleShape legendBg(sf::Vector2f(535.0f, 26.0f));
        legendBg.setPosition({8.0f, 8.0f});
        legendBg.setFillColor(sf::Color(15, 20, 30, 210));
        legendBg.setOutlineThickness(1.0f);
        legendBg.setOutlineColor(sf::Color(60, 72, 95));
        window.draw(legendBg);
        drawText("Legend: [+] Hospital   Amb: Green=Parked  Blue=To Patient  Purple=To Hospital   S1/S2/S3=Severity",
                 14.0f, 14.0f, 11, sf::Color(200, 210, 225));

        if (hoveredPlace >= 0) {
            sf::RectangleShape tipBg(sf::Vector2f(280.0f, 22.0f));
            tipBg.setPosition({8.0f, (float)MAP_H - 18.0f});
            tipBg.setFillColor(sf::Color(15, 20, 30, 220));
            tipBg.setOutlineThickness(1.0f);
            tipBg.setOutlineColor(sf::Color(90, 170, 235));
            window.draw(tipBg);
            drawText("Click to select: " + city.getName(hoveredPlace), 14.0f, (float)MAP_H - 14.0f, 11, sf::Color(150, 220, 255));
        }
    }

    int ambulanceTotalEta(const Ambulance* a) const {
        if (!a->isMoving()) return 0;
        int eta = a->minutesLeft;
        Graph& city = engine->getCity();
        for (int k = a->pathIndex + 1; k < a->pathLength - 1; k++) {
            int t = city.getRoadTime(a->path[k], a->path[k + 1]);
            if (t > 0) eta += t;
        }
        return eta;
    }

    void drawCard(float x, float y, float w, float h) {
        sf::RectangleShape card(sf::Vector2f(w, h));
        card.setPosition({x, y});
        card.setFillColor(sf::Color(24, 30, 44));
        card.setOutlineThickness(1.0f);
        card.setOutlineColor(sf::Color(52, 65, 90));
        window.draw(card);
    }

    sf::FloatRect caseRemoveRect(int row) const {
        float y = (float)(CASE_ROW_Y + row * CASE_ROW_HEIGHT);
        return sf::FloatRect({PANEL_X + 332.0f, y + 3.0f}, {26.0f, (float)CASE_ROW_HEIGHT - 8.0f});
    }

    void removePatientById(int caseId) {
        string error;
        bool freedBed = false;
        int freedHospitalId = 0;
        if (engine->removeCase(caseId, freedBed, freedHospitalId, error)) {
            if (selectedCase == caseId) selectedCase = 0;
            Case* active[MAX_CASES];
            int total = engine->getActiveCases(active, SORT_BY_SEVERITY);
            if (caseScroll > total - CASE_ROWS) caseScroll = total - CASE_ROWS;
            if (caseScroll < 0) caseScroll = 0;

            if (freedBed) {
                Hospital* h = engine->findHospital(freedHospitalId);
                string hName = (h != nullptr) ? ("H" + to_string(h->id) + " " + engine->getCity().getName(h->place))
                                              : ("H" + to_string(freedHospitalId));
                statusLine = "Discharged #" + to_string(caseId) + " to Records & freed 1 bed at " + hName + ".";
            } else {
                statusLine = "Moved #" + to_string(caseId) + " to Records.";
            }
            autoSave();
        } else {
            statusLine = "Could not remove: " + error;
        }
    }

    // ---------- drawing the side panels ----------
    void drawPanels() {
        sf::Color white(236, 240, 246), grey(155, 165, 180), title(120, 195, 255);
        const float cardW = 372.0f;

        // Top summary card
        drawCard(PANEL_X - 5.0f, 10.0f, cardW, 56.0f);
        drawText("Time: Min " + to_string(engine->getClock()), PANEL_X + 6.0f, 16.0f, 15, white);
        drawText(running ? "RUNNING" : "PAUSED", PANEL_X + 125.0f, 17.0f, 13,
                 running ? sf::Color(105, 230, 145) : sf::Color(240, 185, 90));
        drawText("Avg Wait: " + to_string((int)(engine->averageResponseTime() * 10) / 10.0).substr(0, 4) + "m",
                 PANEL_X + 240.0f, 17.0f, 13, grey);
        drawText("Waiting: " + to_string(engine->getWaitingCount()) +
                 "    Free Ambulances: " + to_string(engine->getFreeAmbulanceCount()) + "/" +
                 to_string(engine->getAmbulanceCount()),
                 PANEL_X + 6.0f, 40.0f, 13, grey);

        // Cases card
        drawCard(PANEL_X - 5.0f, 76.0f, cardW, 280.0f);
        drawText("CASES", PANEL_X + 6.0f, 83.0f, 14, title);
        drawText("Hospital / Status", PANEL_X + 184.0f, 85.0f, 11, grey);
        drawText("Free", PANEL_X + 332.0f, 85.0f, 11, grey);

        Case* cases[MAX_CASES];
        int n = engine->getActiveCases(cases, SORT_BY_SEVERITY);
        for (int row = 0; row < CASE_ROWS; row++) {
            int index = caseScroll + row;
            if (index >= n) break;
            Case* c = cases[index];
            float y = (float)(CASE_ROW_Y + row * CASE_ROW_HEIGHT);
            if (c->id == selectedCase || row == hoveredCaseRow) {
                sf::RectangleShape highlight(sf::Vector2f(cardW - 14.0f, (float)CASE_ROW_HEIGHT - 2.0f));
                highlight.setPosition({PANEL_X + 2.0f, y});
                highlight.setFillColor(c->id == selectedCase ? sf::Color(55, 75, 115) : sf::Color(36, 46, 68));
                window.draw(highlight);
            }

            string locationText;
            sf::Color locColor = grey;
            if (c->hospitalId != 0) {
                Hospital* h = engine->findHospital(c->hospitalId);
                string hName = (h != nullptr) ? engine->getCity().getName(h->place).substr(0, 11) : "";
                if (c->status == CASE_DELIVERED) {
                    locationText = "H" + to_string(c->hospitalId) + " " + hName;
                    locColor = sf::Color(125, 225, 155);
                } else {
                    locationText = "-> H" + to_string(c->hospitalId) + " " + hName;
                    locColor = sf::Color(210, 150, 255);
                }
            } else if (c->status == CASE_AMBULANCE_ON_WAY) {
                locationText = "Amb A" + to_string(c->ambulanceId) + " on way";
                locColor = sf::Color(115, 200, 255);
            } else if (c->status == CASE_PICKED_UP) {
                locationText = "Waiting bed";
                locColor = sf::Color(245, 185, 80);
            } else if (c->status == CASE_CANCELLED) {
                locationText = "Cancelled";
            } else {
                locationText = "Waiting (" + to_string(c->waitedMinutes) + "m)";
            }

            drawText("#" + to_string(c->id) + " " + c->patientName.substr(0, 10), PANEL_X + 8.0f, y + 4.0f, 12, white);
            drawText(severityLabel(c->severity).substr(0, 4), PANEL_X + 128.0f, y + 4.0f, 12, severityColor(c->severity));
            drawText(locationText.substr(0, 18), PANEL_X + 184.0f, y + 4.0f, 12, locColor);

            // Inline remove & free-bed button
            sf::FloatRect rmRect = caseRemoveRect(row);
            bool rmHover = (row == hoveredRemoveRow);
            sf::RectangleShape rmBtn(rmRect.size);
            rmBtn.setPosition(rmRect.position);
            rmBtn.setFillColor(rmHover ? sf::Color(200, 55, 65) : sf::Color(95, 42, 48));
            rmBtn.setOutlineThickness(1.0f);
            rmBtn.setOutlineColor(rmHover ? sf::Color::White : sf::Color(175, 85, 95));
            window.draw(rmBtn);
            drawText("X", rmRect.position.x + 8.0f, rmRect.position.y + 1.0f, 11, sf::Color::White);
        }
        if (n == 0) {
            drawText("No active cases. Click '+ Add' or 'Demo'.", PANEL_X + 8.0f, (float)CASE_ROW_Y + 8.0f, 12, grey);
        } else {
            Case* sel = engine->findCase(selectedCase);
            if (sel != nullptr) {
                string info = "#" + to_string(sel->id) + " @ " + engine->getCity().getName(sel->place);
                if (sel->hospitalId != 0) {
                    Hospital* h = engine->findHospital(sel->hospitalId);
                    info += (sel->status == CASE_DELIVERED ? " | In H" : " | To H") + to_string(sel->hospitalId);
                    if (h != nullptr) info += " " + engine->getCity().getName(h->place);
                } else if (sel->ambulanceId != 0) {
                    Ambulance* amb = engine->findAmbulance(sel->ambulanceId);
                    if (amb != nullptr && amb->isMoving() && amb->caseId == sel->id)
                        info += " | A" + to_string(amb->id) + " ETA " + to_string(ambulanceTotalEta(amb)) + "m";
                }
                drawText(info.substr(0, 48), PANEL_X + 6.0f, 330.0f, 12, sf::Color(140, 215, 255));
            } else {
                drawText("Click [X] on any row to remove patient & free bed", PANEL_X + 6.0f, 330.0f, 11, grey);
            }
        }

        // Ambulances card (all 6)
        drawCard(PANEL_X - 5.0f, 366.0f, cardW, 192.0f);
        drawText("AMBULANCES", PANEL_X + 6.0f, 373.0f, 14, title);
        Ambulance* ambulances[MAX_AMBULANCES];
        int ambulanceCount = engine->getAllAmbulances(ambulances);
        for (int i = 0; i < ambulanceCount && i < 6; i++) {
            Ambulance* a = ambulances[i];
            float y = 398.0f + (float)i * 25.0f;
            string text;
            sf::Color c;
            if (a->state == AMB_FREE) {
                text = "A" + to_string(a->id) + "  Parked @ " + engine->getCity().getName(a->currentPlace);
                c = sf::Color(125, 225, 155);
            } else if (a->isMoving()) {
                text = "A" + to_string(a->id) + "  -> " + engine->getCity().getName(a->path[a->pathLength - 1]) +
                       "  (" + to_string(ambulanceTotalEta(a)) + "m, Case #" + to_string(a->caseId) + ")";
                c = (a->state == AMB_TO_PATIENT) ? sf::Color(115, 200, 255) : sf::Color(215, 150, 255);
            } else {
                text = "A" + to_string(a->id) + "  Waiting for hospital bed (Case #" + to_string(a->caseId) + ")";
                c = sf::Color(245, 185, 80);
            }
            drawText(text.substr(0, 46), PANEL_X + 8.0f, y, 12, c);
        }

        // Hospitals card (all 6)
        drawCard(PANEL_X - 5.0f, 568.0f, cardW, 208.0f);
        drawText("HOSPITALS (free / total beds)", PANEL_X + 6.0f, 575.0f, 14, title);
        Hospital* hospitals[MAX_HOSPITALS];
        int hospitalCount = engine->getAllHospitals(hospitals);
        for (int i = 0; i < hospitalCount && i < 6; i++) {
            float y = 602.0f + (float)i * 27.0f;
            Hospital* h = hospitals[i];
            sf::Color bedColor = h->freeBeds == 0 ? sf::Color(255, 100, 100)
                                 : (h->freeBeds <= 3 ? sf::Color(255, 195, 90) : sf::Color(230, 236, 245));
            drawText("H" + to_string(h->id) + "  " + engine->getCity().getName(h->place), PANEL_X + 8.0f, y, 13, white);
            drawText(to_string(h->freeBeds) + " / " + to_string(h->totalBeds) + " beds", PANEL_X + 245.0f, y, 13, bedColor);
        }
    }

    void drawBottom() {
        sf::RectangleShape bar(sf::Vector2f((float)MAP_W - 10.0f, 28.0f));
        bar.setPosition({10.0f, 668.0f});
        bar.setFillColor(sf::Color(28, 36, 52));
        bar.setOutlineThickness(1.0f);
        bar.setOutlineColor(sf::Color(60, 76, 104));
        window.draw(bar);

        drawText(statusLine, 18, 675, 13, sf::Color(255, 225, 130));
        int first = engine->getLogCount() > 3 ? engine->getLogCount() - 3 : 0;
        for (int i = first; i < engine->getLogCount(); i++)
            drawText(engine->getLogLine(i), 14, 706.0f + (float)(i - first) * 20.0f, 12, sf::Color(165, 175, 190));
    }

    // ---------- modal form & records geometry & drawing ----------
    static const int RECORDS_ROWS = 14;
    sf::FloatRect recordsCloseRect() const { return sf::FloatRect({940.0f, 92.0f}, {95.0f, 30.0f}); }
    sf::FloatRect recordsDischargeRect(int row) const {
        float y = 180.0f + (float)row * 30.0f;
        return sf::FloatRect({930.0f, y + 3.0f}, {95.0f, 22.0f});
    }

    void drawRecordsModal() {
        sf::RectangleShape overlay(sf::Vector2f((float)WINDOW_W, (float)WINDOW_H));
        overlay.setFillColor(sf::Color(0, 0, 0, 175));
        window.draw(overlay);

        sf::RectangleShape box(sf::Vector2f(920.0f, 560.0f));
        box.setPosition({140.0f, 75.0f});
        box.setFillColor(sf::Color(26, 32, 46));
        box.setOutlineThickness(2.0f);
        box.setOutlineColor(sf::Color(120, 180, 235));
        window.draw(box);

        Case* allCases[MAX_CASES];
        int total = engine->getSortedCases(allCases, SORT_BY_ID);
        int inHospCount = 0, dischargedCount = 0;
        for (int i = 0; i < total; i++) {
            if (allCases[i]->status == CASE_DELIVERED) inHospCount++;
            else if (allCases[i]->status == CASE_DISCHARGED) dischargedCount++;
        }

        drawText("PATIENT RECORDS", 165.0f, 92.0f, 18, sf::Color::White);
        drawText("Total: " + to_string(total) + "   |   In Hospital: " + to_string(inHospCount) +
                 "   |   Discharged: " + to_string(dischargedCount),
                 365.0f, 96.0f, 13, sf::Color(150, 210, 255));
        drawModalButton(recordsCloseRect(), "Close", sf::Color(95, 60, 65), sf::Color(175, 110, 115));

        sf::Color hdrColor(135, 190, 245);
        drawText("ID", 165.0f, 146.0f, 13, hdrColor);
        drawText("Name", 220.0f, 146.0f, 13, hdrColor);
        drawText("Age", 415.0f, 146.0f, 13, hdrColor);
        drawText("Severity", 480.0f, 146.0f, 13, hdrColor);
        drawText("Hospital", 590.0f, 146.0f, 13, hdrColor);
        drawText("Status", 775.0f, 146.0f, 13, hdrColor);
        drawText("Action", 942.0f, 146.0f, 13, hdrColor);

        sf::RectangleShape divider(sf::Vector2f(870.0f, 1.0f));
        divider.setPosition({165.0f, 170.0f});
        divider.setFillColor(sf::Color(70, 88, 120));
        window.draw(divider);

        if (total == 0) {
            drawText("No patient records yet. Add an emergency or click Demo.", 165.0f, 195.0f, 14, sf::Color(160, 170, 185));
        } else {
            for (int row = 0; row < RECORDS_ROWS; row++) {
                int idx = recordsScroll + row;
                if (idx >= total) break;
                Case* c = allCases[idx];
                float y = 180.0f + (float)row * 30.0f;

                if (row % 2 == 0) {
                    sf::RectangleShape stripe(sf::Vector2f(870.0f, 28.0f));
                    stripe.setPosition({165.0f, y});
                    stripe.setFillColor(sf::Color(32, 40, 58));
                    window.draw(stripe);
                }

                string hospText = "-";
                if (c->hospitalId != 0) {
                    Hospital* h = engine->findHospital(c->hospitalId);
                    hospText = "H" + to_string(c->hospitalId);
                    if (h != nullptr) hospText += " " + engine->getCity().getName(h->place);
                }

                string statusLabel;
                sf::Color statusColor(180, 190, 205);
                if (c->status == CASE_DELIVERED) {
                    statusLabel = "In Hospital";
                    statusColor = sf::Color(110, 230, 145);
                } else if (c->status == CASE_DISCHARGED) {
                    statusLabel = "Discharged";
                    statusColor = sf::Color(115, 200, 255);
                } else if (c->status == CASE_CANCELLED) {
                    statusLabel = "Cancelled";
                    statusColor = sf::Color(150, 155, 165);
                } else if (c->status == CASE_TO_HOSPITAL) {
                    statusLabel = "To Hospital";
                    statusColor = sf::Color(205, 145, 255);
                } else if (c->status == CASE_AMBULANCE_ON_WAY) {
                    statusLabel = "Amb On Way";
                    statusColor = sf::Color(245, 185, 80);
                } else {
                    statusLabel = "Waiting";
                    statusColor = sf::Color(245, 185, 80);
                }

                drawText("#" + to_string(c->id), 165.0f, y + 5.0f, 13, sf::Color(232, 236, 242));
                drawText(c->patientName.substr(0, 20), 220.0f, y + 5.0f, 13, sf::Color::White);
                drawText(to_string(c->age), 418.0f, y + 5.0f, 13, sf::Color(220, 225, 235));
                drawText(to_string(c->severity) + " (" + severityLabel(c->severity) + ")", 480.0f, y + 5.0f, 13, severityColor(c->severity));
                drawText(hospText.substr(0, 18), 590.0f, y + 5.0f, 13, sf::Color(220, 225, 235));
                drawText(statusLabel, 775.0f, y + 5.0f, 13, statusColor);

                if (c->status == CASE_DELIVERED) {
                    drawModalButton(recordsDischargeRect(row), "Discharge", sf::Color(140, 60, 68), sf::Color(215, 105, 115));
                }
            }
        }

        drawText("Scroll with mouse wheel  |  Esc = close", 165.0f, 604.0f, 12, sf::Color(155, 165, 180));
    }

    float formTopY() const { return 145.0f; }
    float formBoxHeight() const { return 295.0f; }
    sf::FloatRect formPlacePrevRect() const { return sf::FloatRect({470.0f, formTopY() + 45.0f}, {28.0f, 26.0f}); }
    sf::FloatRect formPlaceNextRect() const { return sf::FloatRect({692.0f, formTopY() + 45.0f}, {28.0f, 26.0f}); }
    sf::FloatRect formFieldRect(int i) const {
        return sf::FloatRect({470.0f, formTopY() + 85.0f + (float)i * 40.0f}, {250.0f, 26.0f});
    }
    float formSeverityY() const { return formTopY() + 168.0f; }
    sf::FloatRect formSeverityRect(int idx) const {
        return sf::FloatRect({470.0f + (float)idx * 64.0f, formSeverityY()}, {58.0f, 26.0f});
    }
    sf::FloatRect formSubmitRect() const {
        return sf::FloatRect({470.0f, formTopY() + formBoxHeight() - 48.0f}, {135.0f, 32.0f});
    }
    sf::FloatRect formCancelRect() const {
        return sf::FloatRect({615.0f, formTopY() + formBoxHeight() - 48.0f}, {105.0f, 32.0f});
    }

    void drawModalButton(const sf::FloatRect& r, const string& text, sf::Color fill, sf::Color border) {
        bool hov = r.contains(mousePos);
        sf::RectangleShape b(r.size);
        b.setPosition(r.position);
        b.setFillColor(fill);
        b.setOutlineThickness(hov ? 2.0f : 1.0f);
        b.setOutlineColor(hov ? sf::Color::White : border);
        window.draw(b);

        sf::Text t(font, text, 13);
        t.setFillColor(sf::Color::White);
        sf::FloatRect tb = t.getLocalBounds();
        t.setPosition({r.position.x + (r.size.x - tb.size.x) * 0.5f - tb.position.x,
                       r.position.y + (r.size.y - tb.size.y) * 0.5f - tb.position.y});
        window.draw(t);
    }

    void drawForm() {
        if (mode == MODE_RECORDS) {
            drawRecordsModal();
            return;
        }

        sf::RectangleShape overlay(sf::Vector2f((float)WINDOW_W, (float)WINDOW_H));
        overlay.setFillColor(sf::Color(0, 0, 0, 160));
        window.draw(overlay);

        float top = formTopY();
        sf::RectangleShape box(sf::Vector2f(460.0f, formBoxHeight()));
        box.setPosition({290.0f, top});
        box.setFillColor(sf::Color(36, 42, 58));
        box.setOutlineThickness(2);
        box.setOutlineColor(sf::Color(130, 175, 225));
        window.draw(box);

        drawText(formTitle, 312.0f, top + 12.0f, 17, sf::Color::White);

        // Place selector
        drawText("Location", 312.0f, top + 49.0f, 14, sf::Color(175, 188, 210));
        drawModalButton(formPlacePrevRect(), "<", sf::Color(55, 75, 115), sf::Color(120, 155, 210));
        sf::RectangleShape pBox(sf::Vector2f(188.0f, 26.0f));
        pBox.setPosition({501.0f, top + 45.0f});
        pBox.setFillColor(sf::Color(22, 26, 36));
        pBox.setOutlineThickness(1.0f);
        pBox.setOutlineColor(sf::Color(90, 105, 130));
        window.draw(pBox);
        string pName = engine->getCity().isValidPlace(formPlace) ? engine->getCity().getName(formPlace) : "Unknown";
        drawText(pName, 510.0f, top + 49.0f, 13, sf::Color(120, 235, 160));
        drawModalButton(formPlaceNextRect(), ">", sf::Color(55, 75, 115), sf::Color(120, 155, 210));

        // Input fields
        for (int i = 0; i < formFieldCount; i++) {
            sf::FloatRect r = formFieldRect(i);
            drawText(formLabels[i], 312.0f, r.position.y + 4.0f, 14, sf::Color(175, 188, 210));
            sf::RectangleShape field(r.size);
            field.setPosition(r.position);
            field.setFillColor(sf::Color(20, 24, 34));
            field.setOutlineThickness(i == activeField ? 2.0f : 1.0f);
            field.setOutlineColor(i == activeField ? sf::Color(80, 220, 120) : sf::Color(90, 100, 120));
            window.draw(field);
            drawText(formValues[i] + (i == activeField ? "_" : ""), r.position.x + 8.0f, r.position.y + 4.0f, 14, sf::Color::White);
        }

        // Severity selector buttons
        float sy = formSeverityY();
        drawText("Severity", 312.0f, sy + 4.0f, 14, sf::Color(175, 188, 210));
        drawModalButton(formSeverityRect(0), "Auto",
                        formSeverity == 0 ? sf::Color(65, 130, 200) : sf::Color(45, 55, 75),
                        formSeverity == 0 ? sf::Color::White : sf::Color(95, 110, 135));
        const char* sevNames[3] = { "1 Low", "2 Med", "3 High" };
        sf::Color sevFills[3] = { sf::Color(150, 135, 35), sf::Color(180, 105, 30), sf::Color(185, 45, 50) };
        for (int s = 1; s <= 3; s++) {
            bool active = (formSeverity == s);
            drawModalButton(formSeverityRect(s), sevNames[s - 1],
                            active ? sevFills[s - 1] : sf::Color(45, 52, 68),
                            active ? sf::Color::White : sf::Color(90, 100, 120));
        }

        int previewAge = 0;
        int determined = formSeverity;
        if (determined == 0) {
            determined = textToInt(formValues[1], previewAge) ? determineSeverity(previewAge) : 2;
            drawText("Auto-determined severity: " + to_string(determined) + " (" + severityLabel(determined) + ")",
                     312.0f, sy + 34.0f, 12, severityColor(determined));
        } else {
            drawText("Selected severity: " + to_string(determined) + " (" + severityLabel(determined) + ")",
                     312.0f, sy + 34.0f, 12, severityColor(determined));
        }

        drawModalButton(formSubmitRect(), "Dispatch", sf::Color(45, 145, 85), sf::Color(100, 220, 145));
        drawModalButton(formCancelRect(), "Cancel", sf::Color(95, 60, 65), sf::Color(175, 110, 115));
    }

    // ---------- form handling ----------
    void openAddForm() {
        mode = MODE_ADD_FORM;
        formTitle = "Add Emergency";
        formFieldCount = 2;
        formLabels[0] = "Patient name";
        formLabels[1] = "Age (0-120)";
        for (int i = 0; i < 2; i++) formValues[i] = "";
        activeField = 0;
        formPlace = (selectedPlace >= 0) ? selectedPlace : 0;
        selectedPlace = formPlace;
        formSeverity = 0; // Auto by default
    }

    void submitForm() {
        string error;
        int age = 0;

        if (!textToInt(formValues[1], age)) {
            statusLine = "Please enter a valid age (0-120).";
            activeField = 1;
            return;
        }

        int severity = (formSeverity == 0) ? determineSeverity(age) : formSeverity;
        int newId = 0;
        bool ok = engine->addEmergency(formValues[0], age, severity, formPlace, error, true, &newId);
        if (ok) {
            selectedPlace = formPlace;
            selectedCase = newId;
            Case* added = engine->findCase(newId);
            if (added != nullptr && added->ambulanceId != 0) {
                statusLine = "Case #" + to_string(newId) + " (Sev " + to_string(severity) +
                             "): Ambulance A" + to_string(added->ambulanceId) + " dispatched!";
            } else {
                statusLine = "Case #" + to_string(newId) + " (Sev " + to_string(severity) + ") queued.";
            }
            startSimulationIfPaused();
            autoSave();
            mode = MODE_BROWSE;
        } else {
            statusLine = "Rejected: " + error;
        }
    }

    void handleFormClick(float x, float y) {
        if (mode == MODE_RECORDS) {
            if (recordsCloseRect().contains({x, y})) { mode = MODE_BROWSE; return; }
            Case* allCases[MAX_CASES];
            int total = engine->getSortedCases(allCases, SORT_BY_ID);
            for (int row = 0; row < RECORDS_ROWS; row++) {
                int idx = recordsScroll + row;
                if (idx >= total) break;
                if (allCases[idx]->status == CASE_DELIVERED && recordsDischargeRect(row).contains({x, y})) {
                    removePatientById(allCases[idx]->id);
                    return;
                }
            }
            return;
        }

        if (formCancelRect().contains({x, y})) { mode = MODE_BROWSE; return; }
        if (formSubmitRect().contains({x, y})) { submitForm(); return; }

        int count = engine->getCity().getPlaceCount();
        if (count > 0 && formPlacePrevRect().contains({x, y})) {
            formPlace = (formPlace - 1 + count) % count;
            selectedPlace = formPlace;
            return;
        }
        if (count > 0 && formPlaceNextRect().contains({x, y})) {
            formPlace = (formPlace + 1) % count;
            selectedPlace = formPlace;
            return;
        }

        for (int i = 0; i < formFieldCount; i++) {
            if (formFieldRect(i).contains({x, y})) {
                activeField = i;
                return;
            }
        }

        for (int idx = 0; idx < 4; idx++) {
            if (formSeverityRect(idx).contains({x, y})) {
                formSeverity = idx;
                return;
            }
        }
    }

    void handleTyping(char32_t character) {
        if (character == 27) { mode = MODE_BROWSE; return; }                       // Esc
        if (mode == MODE_RECORDS) return;
        if (character == 9) { activeField = (activeField + 1) % formFieldCount; return; }   // Tab
        if (character == 13 || character == 10) {                                  // Enter
            if (activeField < formFieldCount - 1) activeField++;
            else submitForm();
            return;
        }
        string& text = formValues[activeField];
        if (character == 8) {                                                      // Backspace
            if (!text.empty()) text.pop_back();
            return;
        }
        if (character < 32 || character > 126 || text.size() >= 30) return;
        bool numberField = activeField >= 1;
        if (numberField && (character < '0' || character > '9')) return;          // digits only
        text += (char)character;
    }

    // ---------- mouse and buttons ----------
    void updateHover(float x, float y) {
        mousePos = {x, y};
        if (mode != MODE_BROWSE) return;

        for (int i = 0; i < BUTTON_COUNT; i++)
            buttons[i]->setHovered(buttons[i]->contains(x, y));

        hoveredPlace = -1;
        if (x < MAP_W && y < MAP_H + 10) {
            Graph& city = engine->getCity();
            float bestDist = 22.0f;
            for (int p = 0; p < city.getPlaceCount(); p++) {
                sf::Vector2f pos = placePosition(p);
                float d = hypot(pos.x - x, pos.y - y);
                if (d < bestDist) {
                    bestDist = d;
                    hoveredPlace = p;
                }
            }
        }

        hoveredCaseRow = -1;
        hoveredRemoveRow = -1;
        if (x >= PANEL_X - 3 && y >= CASE_ROW_Y && y < CASE_ROW_Y + CASE_ROWS * CASE_ROW_HEIGHT) {
            int row = (int)((y - CASE_ROW_Y) / CASE_ROW_HEIGHT);
            Case* active[MAX_CASES];
            int activeCount = engine->getActiveCases(active, SORT_BY_SEVERITY);
            if (caseScroll + row < activeCount) {
                hoveredCaseRow = row;
                if (caseRemoveRect(row).contains({x, y})) hoveredRemoveRow = row;
            }
        }
    }

    void handleButton(int id) {
        if (id == BTN_START) {
            running = !running;
            buttons[BTN_START]->setText(running ? "Pause" : "Start");
            if (running) {
                buttons[BTN_START]->setColors(sf::Color(180, 115, 35), sf::Color(215, 140, 45), sf::Color(250, 190, 95));
            } else {
                buttons[BTN_START]->setColors(sf::Color(45, 135, 80), sf::Color(65, 170, 105), sf::Color(120, 220, 155));
            }
            tickClock.restart();
        } else if (id == BTN_ADD) {
            openAddForm();
        } else if (id == BTN_DEMO) {
            files.clearMessages();
            int beforeCount = engine->getCaseCount();
            int added = files.loadDemoCases(*engine);
            if (added > 0) {
                Case* cases[MAX_CASES];
                int total = engine->getSortedCases(cases, SORT_BY_ID);
                if (total > beforeCount) selectedCase = cases[beforeCount]->id;
                startSimulationIfPaused();
                autoSave();
            }
            statusLine = to_string(added) + " demo cases added & dispatched. " + files.getMessages().substr(0, 60);
        } else if (id == BTN_REMOVE) {
            if (selectedCase == 0) { statusLine = "Click a case row (or its [X] button) to remove & free bed."; return; }
            removePatientById(selectedCase);
        } else if (id == BTN_RECORDS) {
            recordsScroll = 0;
            mode = MODE_RECORDS;
        } else if (id == BTN_SPEED) {
            speedIndex = (speedIndex + 1) % 3;
            buttons[BTN_SPEED]->setText(speedLabel());
            statusLine = "Simulation speed set to " + speedLabel() + ".";
        }
    }

    void handleClick(float x, float y) {
        for (int i = 0; i < BUTTON_COUNT; i++) {
            if (buttons[i]->contains(x, y)) { handleButton(i); return; }
        }

        if (x < MAP_W && y < MAP_H + 10) {
            Graph& city = engine->getCity();
            int bestPlace = -1;
            float bestDist = 22.0f;
            for (int p = 0; p < city.getPlaceCount(); p++) {
                sf::Vector2f pos = placePosition(p);
                float d = hypot(pos.x - x, pos.y - y);
                if (d < bestDist) {
                    bestDist = d;
                    bestPlace = p;
                }
            }
            if (bestPlace >= 0) {
                selectedPlace = bestPlace;
                statusLine = "Selected " + city.getName(bestPlace) + " — click '+ Add' to dispatch.";
                return;
            }
        } else if (x >= PANEL_X - 3 && y >= CASE_ROW_Y && y < CASE_ROW_Y + CASE_ROWS * CASE_ROW_HEIGHT) {
            int row = (int)((y - CASE_ROW_Y) / CASE_ROW_HEIGHT);
            Case* cases[MAX_CASES];
            int n = engine->getActiveCases(cases, SORT_BY_SEVERITY);
            if (caseScroll + row < n) {
                int clickedId = cases[caseScroll + row]->id;
                if (caseRemoveRect(row).contains({x, y})) {
                    removePatientById(clickedId);
                } else {
                    selectedCase = clickedId;
                    statusLine = "Selected case #" + to_string(selectedCase) + ".";
                }
            }
        }
    }

public:
    PulsePathApp()
        : window(chooseInitialVideoMode(), "PulsePath - Emergency Dispatch"),
          engine(new Dispatcher()), files("data/"), running(false), speedIndex(0),
          selectedPlace(-1), hoveredPlace(-1), selectedCase(0), hoveredCaseRow(-1),
          hoveredRemoveRow(-1), caseScroll(0), recordsScroll(0), mode(MODE_BROWSE), formFieldCount(0),
          activeField(0), formPlace(0), formSeverity(0) {
        for (int i = 0; i < BUTTON_COUNT; i++) buttons[i] = nullptr;
        window.setFramerateLimit(60);
        updateView(window.getSize().x, window.getSize().y);
    }

    ~PulsePathApp() {
        delete engine;
        for (int i = 0; i < BUTTON_COUNT; i++) delete buttons[i];
    }

    bool start() {
        const char* fontPaths[] = {
            "data/font.ttf", "C:/Windows/Fonts/arial.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
            "/System/Library/Fonts/Supplemental/Arial.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf"
        };
        bool fontLoaded = false;
        for (int i = 0; i < 5 && !fontLoaded; i++) fontLoaded = font.openFromFile(fontPaths[i]);
        if (!fontLoaded) {
            cout << "No font found. Copy any .ttf file to data/font.ttf\n";
            return false;
        }

        const char* names[BUTTON_COUNT] = { "Start", "+ Add", "Demo", "Remove", "Records", "Speed 1x" };
        for (int i = 0; i < BUTTON_COUNT; i++)
            buttons[i] = new Button(names[i], 10.0f + (float)i * 132.0f, 622.0f, 124.0f, 36.0f, font, 14);

        buttons[BTN_START]->setColors(sf::Color(45, 135, 80), sf::Color(65, 170, 105), sf::Color(120, 220, 155));
        buttons[BTN_ADD]->setColors(sf::Color(180, 55, 65), sf::Color(220, 75, 85), sf::Color(245, 140, 145));
        buttons[BTN_RECORDS]->setColors(sf::Color(55, 85, 135), sf::Color(75, 115, 175), sf::Color(135, 180, 235));
        buttons[BTN_SPEED]->setColors(sf::Color(55, 70, 100), sf::Color(80, 105, 145), sf::Color(130, 165, 215));

        statusLine = files.loadAll(*engine)
            ? "Ready: 5 hospitals & 5 ambulances parked. Click '+ Add' or 'Demo' (auto-saves)."
            : "Load problem: " + files.getMessages().substr(0, 90);
        return true;
    }

    void run() {
        while (window.isOpen()) {
            while (const optional<sf::Event> event = window.pollEvent()) {
                if (event->is<sf::Event::Closed>()) {
                    autoSave();
                    window.close();
                } else if (const auto* resized = event->getIf<sf::Event::Resized>()) {
                    updateView(resized->size.x, resized->size.y);
                } else if (const auto* moved = event->getIf<sf::Event::MouseMoved>()) {
                    sf::Vector2f worldPos = window.mapPixelToCoords(moved->position);
                    updateHover(worldPos.x, worldPos.y);
                } else if (const auto* click = event->getIf<sf::Event::MouseButtonPressed>()) {
                    if (click->button == sf::Mouse::Button::Left) {
                        sf::Vector2f worldPos = window.mapPixelToCoords(click->position);
                        if (mode == MODE_BROWSE) handleClick(worldPos.x, worldPos.y);
                        else handleFormClick(worldPos.x, worldPos.y);
                    }
                } else if (const auto* typed = event->getIf<sf::Event::TextEntered>()) {
                    if (mode != MODE_BROWSE) handleTyping(typed->unicode);
                } else if (const auto* wheel = event->getIf<sf::Event::MouseWheelScrolled>()) {
                    if (mode == MODE_BROWSE) {
                        caseScroll -= (int)wheel->delta;
                        Case* active[MAX_CASES];
                        int total = engine->getActiveCases(active, SORT_BY_SEVERITY);
                        if (caseScroll > total - CASE_ROWS) caseScroll = total - CASE_ROWS;
                        if (caseScroll < 0) caseScroll = 0;
                    } else if (mode == MODE_RECORDS) {
                        recordsScroll -= (int)wheel->delta;
                        int total = engine->getCaseCount();
                        if (recordsScroll > total - RECORDS_ROWS) recordsScroll = total - RECORDS_ROWS;
                        if (recordsScroll < 0) recordsScroll = 0;
                    }
                }
            }

            float stepSeconds = secondsPerMinute();
            if (running && mode == MODE_BROWSE && tickClock.getElapsedTime().asSeconds() >= stepSeconds) {
                engine->tick();
                autoSave();
                tickClock.restart();
            }
            float tickFraction = tickClock.getElapsedTime().asSeconds() / stepSeconds;
            if (tickFraction > 1.0f) tickFraction = 1.0f;

            window.clear(sf::Color(16, 20, 28));
            drawMap(tickFraction);
            drawPanels();
            for (int i = 0; i < BUTTON_COUNT; i++) buttons[i]->draw(window);
            drawBottom();
            if (mode != MODE_BROWSE) drawForm();
            window.display();
        }
    }
};

int main() {
    PulsePathApp app;
    if (app.start()) app.run();
    return 0;
}