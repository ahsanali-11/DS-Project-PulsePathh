#pragma once
#include "DataStructures.h"
#include "Helpers.h"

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
