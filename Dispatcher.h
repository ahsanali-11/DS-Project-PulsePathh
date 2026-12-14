#pragma once
#include "Models.h"
#include "Helpers.h"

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
