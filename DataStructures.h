#pragma once

#include "Models.h"

const int MAX_CASES = 1000;
const int MAX_AMBULANCES = 50;
const int MAX_HOSPITALS = 20;
const int HASH_BUCKET_COUNT = 101;
const int INFINITE_TIME = 1000000000;

// FIFO queue: new calls wait here until the dispatch system checks them.
class CaseQueue {
private:
    struct Node {
        Case* value;
        Node* next;

        Node(Case* caseRecord) : value(caseRecord), next(NULL) {}
    };

    Node* front;
    Node* back;
    int itemCount;

public:
    CaseQueue() : front(NULL), back(NULL), itemCount(0) {}

    ~CaseQueue() {
        Case* unused;
        while (removeFront(unused)) {}
    }

    void addBack(Case* caseRecord) {
        Node* newNode = new Node(caseRecord);
        if (back == NULL) {
            front = newNode;
            back = newNode;
        } else {
            back->next = newNode;
            back = newNode;
        }
        itemCount++;
    }

    bool removeFront(Case*& caseRecord) {
        if (front == NULL) return false;
        Node* oldFront = front;
        caseRecord = oldFront->value;
        front = front->next;
        if (front == NULL) back = NULL;
        delete oldFront;
        itemCount--;
        return true;
    }

    bool isEmpty() const { return itemCount == 0; }
    int size() const { return itemCount; }
};

// Max-heap: the most severe case is at position zero.
class CasePriorityHeap {
private:
    Case** items;
    int itemCount;
    int capacity;

    bool hasHigherPriority(Case* first, Case* second) const {
        if (first->severity != second->severity)
            return first->severity > second->severity;
        if (first->callTime != second->callTime)
            return first->callTime < second->callTime;
        return first->id < second->id;
    }

    void grow() {
        int newCapacity = capacity * 2;
        Case** newItems = new Case*[newCapacity];
        for (int i = 0; i < itemCount; i++) newItems[i] = items[i];
        delete[] items;
        items = newItems;
        capacity = newCapacity;
    }

    void moveUp(int index) {
        while (index > 0) {
            int parent = (index - 1) / 2;
            if (!hasHigherPriority(items[index], items[parent])) break;
            Case* temporary = items[index];
            items[index] = items[parent];
            items[parent] = temporary;
            index = parent;
        }
    }

    void moveDown(int index) {
        while (true) {
            int leftChild = index * 2 + 1;
            int rightChild = index * 2 + 2;
            int highest = index;
            if (leftChild < itemCount &&
                hasHigherPriority(items[leftChild], items[highest]))
                highest = leftChild;
            if (rightChild < itemCount &&
                hasHigherPriority(items[rightChild], items[highest]))
                highest = rightChild;
            if (highest == index) break;

            Case* temporary = items[index];
            items[index] = items[highest];
            items[highest] = temporary;
            index = highest;
        }
    }

    void removeAt(int index) {
        itemCount--;
        if (index == itemCount) return;
        items[index] = items[itemCount];
        moveUp(index);
        moveDown(index);
    }

public:
    CasePriorityHeap() : items(new Case*[16]), itemCount(0), capacity(16) {}
    ~CasePriorityHeap() { delete[] items; }

    void add(Case* caseRecord) {
        if (itemCount == capacity) grow();
        items[itemCount] = caseRecord;
        moveUp(itemCount);
        itemCount++;
    }

    bool peek(Case*& caseRecord) const {
        if (itemCount == 0) return false;
        caseRecord = items[0];
        return true;
    }

    bool removeTop(Case*& caseRecord) {
        if (itemCount == 0) return false;
        caseRecord = items[0];
        removeAt(0);
        return true;
    }

    bool removeCase(int caseId) {
        for (int i = 0; i < itemCount; i++) {
            if (items[i]->id == caseId) {
                removeAt(i);
                return true;
            }
        }
        return false;
    }

    bool isEmpty() const { return itemCount == 0; }
    int size() const { return itemCount; }
};

// Case ID hash table. Each bucket is a linked chain for collisions.
class CaseHashTable {
private:
    struct Node {
        int id;
        Case* value;
        Node* next;

        Node(int key, Case* record, Node* following)
            : id(key), value(record), next(following) {}
    };

    Node* buckets[HASH_BUCKET_COUNT];
    int itemCount;

    int bucketFor(int id) const {
        int bucket = id % HASH_BUCKET_COUNT;
        if (bucket < 0) bucket += HASH_BUCKET_COUNT;
        return bucket;
    }

public:
    CaseHashTable() : itemCount(0) {
        for (int i = 0; i < HASH_BUCKET_COUNT; i++) buckets[i] = NULL;
    }

    ~CaseHashTable() {
        for (int i = 0; i < HASH_BUCKET_COUNT; i++) {
            Node* current = buckets[i];
            while (current != NULL) {
                Node* next = current->next;
                delete current->value;
                delete current;
                current = next;
            }
        }
    }

    bool insert(Case* record) {
        if (find(record->id) != NULL) return false;
        int bucket = bucketFor(record->id);
        buckets[bucket] = new Node(record->id, record, buckets[bucket]);
        itemCount++;
        return true;
    }

    Case* find(int id) const {
        Node* current = buckets[bucketFor(id)];
        while (current != NULL) {
            if (current->id == id) return current->value;
            current = current->next;
        }
        return NULL;
    }

    int getAll(Case** output, int maximum) const {
        int written = 0;
        for (int i = 0; i < HASH_BUCKET_COUNT && written < maximum; i++) {
            Node* current = buckets[i];
            while (current != NULL && written < maximum) {
                output[written] = current->value;
                written++;
                current = current->next;
            }
        }
        return written;
    }

    int size() const { return itemCount; }
};

class AmbulanceHashTable {
private:
    struct Node {
        int id;
        Ambulance* value;
        Node* next;

        Node(int key, Ambulance* record, Node* following)
            : id(key), value(record), next(following) {}
    };

    Node* buckets[HASH_BUCKET_COUNT];
    int itemCount;

public:
    AmbulanceHashTable() : itemCount(0) {
        for (int i = 0; i < HASH_BUCKET_COUNT; i++) buckets[i] = NULL;
    }

    ~AmbulanceHashTable() {
        for (int i = 0; i < HASH_BUCKET_COUNT; i++) {
            Node* current = buckets[i];
            while (current != NULL) {
                Node* next = current->next;
                delete current->value;
                delete current;
                current = next;
            }
        }
    }

    bool insert(Ambulance* record) {
        int bucket = record->id % HASH_BUCKET_COUNT;
        if (find(record->id) != NULL) return false;
        buckets[bucket] = new Node(record->id, record, buckets[bucket]);
        itemCount++;
        return true;
    }

    Ambulance* find(int id) const {
        int bucket = id % HASH_BUCKET_COUNT;
        if (bucket < 0) bucket += HASH_BUCKET_COUNT;
        Node* current = buckets[bucket];
        while (current != NULL) {
            if (current->id == id) return current->value;
            current = current->next;
        }
        return NULL;
    }

    int getAll(Ambulance** output, int maximum) const {
        int written = 0;
        for (int i = 0; i < HASH_BUCKET_COUNT && written < maximum; i++) {
            Node* current = buckets[i];
            while (current != NULL && written < maximum) {
                output[written++] = current->value;
                current = current->next;
            }
        }
        return written;
    }

    int size() const { return itemCount; }
};

class HospitalHashTable {
private:
    struct Node {
        int id;
        Hospital* value;
        Node* next;

        Node(int key, Hospital* record, Node* following)
            : id(key), value(record), next(following) {}
    };

    Node* buckets[HASH_BUCKET_COUNT];
    int itemCount;

public:
    HospitalHashTable() : itemCount(0) {
        for (int i = 0; i < HASH_BUCKET_COUNT; i++) buckets[i] = NULL;
    }

    ~HospitalHashTable() {
        for (int i = 0; i < HASH_BUCKET_COUNT; i++) {
            Node* current = buckets[i];
            while (current != NULL) {
                Node* next = current->next;
                delete current->value;
                delete current;
                current = next;
            }
        }
    }

    bool insert(Hospital* record) {
        int bucket = record->id % HASH_BUCKET_COUNT;
        if (find(record->id) != NULL) return false;
        buckets[bucket] = new Node(record->id, record, buckets[bucket]);
        itemCount++;
        return true;
    }

    Hospital* find(int id) const {
        int bucket = id % HASH_BUCKET_COUNT;
        if (bucket < 0) bucket += HASH_BUCKET_COUNT;
        Node* current = buckets[bucket];
        while (current != NULL) {
            if (current->id == id) return current->value;
            current = current->next;
        }
        return NULL;
    }

    int getAll(Hospital** output, int maximum) const {
        int written = 0;
        for (int i = 0; i < HASH_BUCKET_COUNT && written < maximum; i++) {
            Node* current = buckets[i];
            while (current != NULL && written < maximum) {
                output[written++] = current->value;
                current = current->next;
            }
        }
        return written;
    }

    int size() const { return itemCount; }
};

// AVL tree stores the IDs of ambulances that are currently free.
class AmbulanceAVLTree {
private:
    struct Node {
        int id;
        int height;
        Node* left;
        Node* right;

        Node(int value) : id(value), height(1), left(NULL), right(NULL) {}
    };

    Node* root;
    int itemCount;

    int height(Node* node) const {
        if (node == NULL) return 0;
        return node->height;
    }

    int larger(int first, int second) const {
        return first > second ? first : second;
    }

    void updateHeight(Node* node) {
        node->height = 1 + larger(height(node->left), height(node->right));
    }

    int balance(Node* node) const {
        return height(node->left) - height(node->right);
    }

    Node* rotateRight(Node* top) {
        Node* newTop = top->left;
        top->left = newTop->right;
        newTop->right = top;
        updateHeight(top);
        updateHeight(newTop);
        return newTop;
    }

    Node* rotateLeft(Node* top) {
        Node* newTop = top->right;
        top->right = newTop->left;
        newTop->left = top;
        updateHeight(top);
        updateHeight(newTop);
        return newTop;
    }

    Node* balanceNode(Node* node) {
        if (node == NULL) return NULL;
        updateHeight(node);
        int difference = balance(node);

        if (difference > 1) {
            if (balance(node->left) < 0) node->left = rotateLeft(node->left);
            return rotateRight(node);
        }
        if (difference < -1) {
            if (balance(node->right) > 0) node->right = rotateRight(node->right);
            return rotateLeft(node);
        }
        return node;
    }

    Node* insertNode(Node* node, int id, bool& inserted) {
        if (node == NULL) {
            inserted = true;
            return new Node(id);
        }
        if (id < node->id) node->left = insertNode(node->left, id, inserted);
        else if (id > node->id) node->right = insertNode(node->right, id, inserted);
        else return node;
        return balanceNode(node);
    }

    Node* removeNode(Node* node, int id, bool& removed) {
        if (node == NULL) return NULL;
        if (id < node->id) node->left = removeNode(node->left, id, removed);
        else if (id > node->id) node->right = removeNode(node->right, id, removed);
        else {
            removed = true;
            if (node->left == NULL || node->right == NULL) {
                Node* child = node->left != NULL ? node->left : node->right;
                delete node;
                return child;
            }

            // Replace a two-child node with the smallest ID from its right side.
            Node* successor = node->right;
            while (successor->left != NULL) successor = successor->left;
            node->id = successor->id;
            bool successorRemoved = false;
            node->right = removeNode(node->right, successor->id, successorRemoved);
        }
        return balanceNode(node);
    }

    void destroy(Node* node) {
        if (node == NULL) return;
        destroy(node->left);
        destroy(node->right);
        delete node;
    }

    void writeInOrder(Node* node, int* output, int& position) const {
        if (node == NULL) return;
        writeInOrder(node->left, output, position);
        output[position] = node->id;
        position++;
        writeInOrder(node->right, output, position);
    }

public:
    AmbulanceAVLTree() : root(NULL), itemCount(0) {}
    ~AmbulanceAVLTree() { destroy(root); }

    bool insert(int id) {
        bool inserted = false;
        root = insertNode(root, id, inserted);
        if (inserted) itemCount++;
        return inserted;
    }

    bool remove(int id) {
        bool removed = false;
        root = removeNode(root, id, removed);
        if (removed) itemCount--;
        return removed;
    }

    bool contains(int id) const {
        Node* current = root;
        while (current != NULL) {
            if (current->id == id) return true;
            current = id < current->id ? current->left : current->right;
        }
        return false;
    }

    int getInOrder(int* output) const {
        int position = 0;
        writeInOrder(root, output, position);
        return position;
    }

    int size() const { return itemCount; }
    bool isEmpty() const { return itemCount == 0; }
};

// Weighted city graph. Every road is stored twice because roads are two-way.
class Graph {
private:
    struct Road {
        int destination;
        int minutes;
        Road* next;

        Road(int place, int travelTime, Road* following)
            : destination(place), minutes(travelTime), next(following) {}
    };

    string placeNames[MAX_PLACES];
    int xPositions[MAX_PLACES];
    int yPositions[MAX_PLACES];
    Road* roads[MAX_PLACES];
    int placeCount;

public:
    Graph() : placeCount(0) {
        for (int i = 0; i < MAX_PLACES; i++) roads[i] = NULL;
    }

    ~Graph() {
        for (int place = 0; place < placeCount; place++) {
            Road* current = roads[place];
            while (current != NULL) {
                Road* next = current->next;
                delete current;
                current = next;
            }
        }
    }

    int addPlace(const string& name, int x, int y) {
        if (placeCount >= MAX_PLACES || findPlace(name) >= 0) return -1;
        placeNames[placeCount] = name;
        xPositions[placeCount] = x;
        yPositions[placeCount] = y;
        placeCount++;
        return placeCount - 1;
    }

    bool addRoad(int first, int second, int minutes) {
        if (!isValidPlace(first) || !isValidPlace(second)) return false;
        if (first == second || minutes <= 0 || getRoadTime(first, second) >= 0) return false;
        roads[first] = new Road(second, minutes, roads[first]);
        roads[second] = new Road(first, minutes, roads[second]);
        return true;
    }

    int findPlace(const string& name) const {
        for (int i = 0; i < placeCount; i++)
            if (placeNames[i] == name) return i;
        return -1;
    }

    int getRoadTime(int first, int second) const {
        if (!isValidPlace(first) || !isValidPlace(second)) return -1;
        Road* current = roads[first];
        while (current != NULL) {
            if (current->destination == second) return current->minutes;
            current = current->next;
        }
        return -1;
    }

    int getNeighbours(int place, int* neighbourIds, int* minutes) const {
        if (!isValidPlace(place)) return 0;
        int count = 0;
        Road* current = roads[place];
        while (current != NULL && count < MAX_PLACES) {
            neighbourIds[count] = current->destination;
            minutes[count] = current->minutes;
            count++;
            current = current->next;
        }
        return count;
    }

    bool isValidPlace(int place) const {
        return place >= 0 && place < placeCount;
    }

    int getPlaceCount() const { return placeCount; }
    const string& getName(int place) const { return placeNames[place]; }
    int getX(int place) const { return xPositions[place]; }
    int getY(int place) const { return yPositions[place]; }

    // Dijkstra repeatedly chooses the nearest unvisited place, then relaxes
    // the roads from it. The previous array is used later to rebuild the route.
    void shortestPaths(int source, int* distance, int* previous) const {
        bool visited[MAX_PLACES];
        for (int i = 0; i < placeCount; i++) {
            distance[i] = INFINITE_TIME;
            previous[i] = -1;
            visited[i] = false;
        }
        if (!isValidPlace(source)) return;
        distance[source] = 0;

        for (int step = 0; step < placeCount; step++) {
            int nearest = -1;
            for (int place = 0; place < placeCount; place++) {
                if (!visited[place] &&
                    (nearest == -1 || distance[place] < distance[nearest]))
                    nearest = place;
            }
            if (nearest == -1 || distance[nearest] == INFINITE_TIME) break;
            visited[nearest] = true;

            Road* road = roads[nearest];
            while (road != NULL) {
                int newDistance = distance[nearest] + road->minutes;
                if (newDistance < distance[road->destination]) {
                    distance[road->destination] = newDistance;
                    previous[road->destination] = nearest;
                }
                road = road->next;
            }
        }
    }

    int buildPath(const int* previous, int source, int target, int* path) const {
        if (!isValidPlace(source) || !isValidPlace(target)) return 0;
        int backwards[MAX_PLACES];
        int length = 0;
        int current = target;

        while (current >= 0 && length < MAX_PLACES) {
            backwards[length] = current;
            length++;
            if (current == source) break;
            current = previous[current];
        }
        if (length == 0 || backwards[length - 1] != source) return 0;

        for (int i = 0; i < length; i++) path[i] = backwards[length - 1 - i];
        return length;
    }
};

bool caseComesBefore(Case* first, Case* second, int sortMode);
void mergeSortCases(Case** cases, int count, int sortMode);

inline bool caseComesBefore(Case* first, Case* second, int sortMode) {
    if (sortMode == SORT_BY_SEVERITY && first->severity != second->severity)
        return first->severity > second->severity;
    if (sortMode == SORT_BY_WAIT && first->waitedMinutes != second->waitedMinutes)
        return first->waitedMinutes > second->waitedMinutes;
    return first->id < second->id;
}

inline void mergeSortCaseRange(Case** cases, Case** temporary, int first,
                               int last, int sortMode) {
    if (first >= last) return;
    int middle = (first + last) / 2;
    mergeSortCaseRange(cases, temporary, first, middle, sortMode);
    mergeSortCaseRange(cases, temporary, middle + 1, last, sortMode);

    int left = first;
    int right = middle + 1;
    int output = first;
    while (left <= middle && right <= last) {
        if (caseComesBefore(cases[right], cases[left], sortMode))
            temporary[output++] = cases[right++];
        else
            temporary[output++] = cases[left++];
    }
    while (left <= middle) temporary[output++] = cases[left++];
    while (right <= last) temporary[output++] = cases[right++];
    for (int i = first; i <= last; i++) cases[i] = temporary[i];
}

inline void mergeSortCases(Case** cases, int count, int sortMode) {
    if (count < 2) return;
    Case** temporary = new Case*[count];
    mergeSortCaseRange(cases, temporary, 0, count - 1, sortMode);
    delete[] temporary;
}
