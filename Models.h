#pragma once

#include <string>

using namespace std;

const int MAX_PLACES = 50;

enum CaseStatus {
    CASE_WAITING,
    CASE_AMBULANCE_ON_WAY,
    CASE_PICKED_UP,
    CASE_TO_HOSPITAL,
    CASE_DELIVERED,
    CASE_DISCHARGED,
    CASE_CANCELLED
};

enum AmbulanceState {
    AMB_FREE,
    AMB_TO_PATIENT,
    AMB_TO_HOSPITAL,
    AMB_WAITING_FOR_BED
};

enum SortMode {
    SORT_BY_ID,
    SORT_BY_SEVERITY,
    SORT_BY_WAIT
};

inline string caseStatusName(int status) {
    if (status == CASE_WAITING) return "Waiting";
    if (status == CASE_AMBULANCE_ON_WAY) return "Ambulance on way";
    if (status == CASE_PICKED_UP) return "Picked up";
    if (status == CASE_TO_HOSPITAL) return "To hospital";
    if (status == CASE_DELIVERED) return "In hospital";
    if (status == CASE_DISCHARGED) return "Discharged";
    if (status == CASE_CANCELLED) return "Cancelled";
    return "Unknown";
}

inline string ambulanceStateName(int state) {
    if (state == AMB_FREE) return "Available";
    if (state == AMB_TO_PATIENT) return "To patient";
    if (state == AMB_TO_HOSPITAL) return "To hospital";
    if (state == AMB_WAITING_FOR_BED) return "Waiting for bed";
    return "Unknown";
}

// Each case owns a short linked list of events so its history stays attached
// to the case for as long as the record exists.
class TimelineList {
public:
    struct Node {
        string text;
        Node* next;

        Node(const string& value) : text(value), next(NULL) {}
    };

private:
    Node* first;
    Node* last;
    int itemCount;

public:
    TimelineList() : first(NULL), last(NULL), itemCount(0) {}

    ~TimelineList() {
        Node* current = first;
        while (current != NULL) {
            Node* next = current->next;
            delete current;
            current = next;
        }
    }

    void add(const string& text) {
        Node* newNode = new Node(text);
        if (first == NULL) {
            first = newNode;
            last = newNode;
        } else {
            last->next = newNode;
            last = newNode;
        }
        itemCount++;
    }

    Node* getFirst() const { return first; }
    int size() const { return itemCount; }
};

class Case {
public:
    int id;
    string patientName;
    int age;
    int severity;
    int place;
    int status;
    int callTime;
    int pickupTime;
    int deliveredTime;
    int waitedMinutes;
    int ambulanceId;
    int hospitalId;
    TimelineList timeline;

    Case(int caseId, const string& name, int patientAge, int caseSeverity,
         int patientPlace, int now)
        : id(caseId), patientName(name), age(patientAge), severity(caseSeverity),
          place(patientPlace), status(CASE_WAITING), callTime(now), pickupTime(-1),
          deliveredTime(-1), waitedMinutes(0), ambulanceId(0), hospitalId(0) {}

    void addEvent(int time, const string& message) {
        timeline.add("Minute " + to_string(time) + ": " + message);
    }

    int responseTime() const {
        if (pickupTime < 0) return -1;
        return pickupTime - callTime;
    }
};

class Hospital {
public:
    int id;
    int place;
    int totalBeds;
    int freeBeds;

    Hospital(int hospitalId, int hospitalPlace, int beds, int availableBeds)
        : id(hospitalId), place(hospitalPlace), totalBeds(beds), freeBeds(availableBeds) {}

    bool hasFreeBed() const { return freeBeds > 0; }
};

class Ambulance {
public:
    int id;
    int stationPlace;
    int currentPlace;
    int state;
    int caseId;
    int path[MAX_PLACES];
    int pathLength;
    int pathIndex;
    int minutesLeft;
    int segmentTime;

    Ambulance(int ambulanceId, int station)
        : id(ambulanceId), stationPlace(station), currentPlace(station), state(AMB_FREE),
          caseId(0), pathLength(0), pathIndex(0), minutesLeft(0), segmentTime(0) {}

    void startTrip(const int* newPath, int length, int firstRoadMinutes) {
        if (length <= 0 || length > MAX_PLACES) return;
        for (int i = 0; i < length; i++) path[i] = newPath[i];
        pathLength = length;
        pathIndex = 0;
        currentPlace = path[0];
        minutesLeft = length > 1 ? firstRoadMinutes : 0;
        segmentTime = minutesLeft;
    }

    bool isMoving() const {
        return (state == AMB_TO_PATIENT || state == AMB_TO_HOSPITAL)
            && pathLength > 1 && pathIndex < pathLength - 1;
    }

    float progressOnRoad(float tickFraction) const {
        if (segmentTime <= 0) return 0.0f;
        float elapsed = (float)(segmentTime - minutesLeft) + tickFraction;
        float progress = elapsed / (float)segmentTime;
        if (progress < 0.0f) progress = 0.0f;
        if (progress > 1.0f) progress = 1.0f;
        return progress;
    }
};
