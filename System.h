#pragma once

#include "DataStructures.h"
#include <string>

using namespace std;

const int MAX_EVENT_LOG = 20;

class PulsePathSystem {
private:
    Graph city;
    CaseHashTable cases;
    AmbulanceHashTable ambulances;
    HospitalHashTable hospitals;
    CaseQueue incomingCalls;
    CasePriorityHeap waitingCases;
    AmbulanceAVLTree freeAmbulances;

    int clock;
    int nextCaseId;
    string eventLog[MAX_EVENT_LOG];
    int logCount;
    int totalLogged;

    void addLog(const string& message) {
        string line = "Minute " + to_string(clock) + ": " + message;
        if (logCount < MAX_EVENT_LOG) {
            eventLog[logCount] = line;
            logCount++;
        } else {
            for (int i = 1; i < MAX_EVENT_LOG; i++) eventLog[i - 1] = eventLog[i];
            eventLog[MAX_EVENT_LOG - 1] = line;
        }
        totalLogged++;
    }

    void moveIncomingCallsToHeap() {
        Case* caseRecord;
        while (incomingCalls.removeFront(caseRecord)) {
            if (caseRecord->status == CASE_WAITING) waitingCases.add(caseRecord);
        }
    }

    void updateWaitingTimes() {
        Case* allCases[MAX_CASES];
        int count = cases.getAll(allCases, MAX_CASES);
        for (int i = 0; i < count; i++) {
            Case* caseRecord = allCases[i];
            if (caseRecord->pickupTime < 0 && caseRecord->status != CASE_CANCELLED)
                caseRecord->waitedMinutes = clock - caseRecord->callTime;
        }
    }

    Ambulance* findNearestFreeAmbulance(const int* distances) {
        int freeIds[MAX_AMBULANCES];
        int count = freeAmbulances.getInOrder(freeIds);
        Ambulance* nearest = NULL;
        int shortestTime = INFINITE_TIME;

        for (int i = 0; i < count; i++) {
            Ambulance* ambulance = ambulances.find(freeIds[i]);
            if (ambulance != NULL && distances[ambulance->currentPlace] < shortestTime) {
                nearest = ambulance;
                shortestTime = distances[ambulance->currentPlace];
            }
        }
        return nearest;
    }

    Hospital* findNearestHospitalWithBed(const int* distances) {
        Hospital* allHospitals[MAX_HOSPITALS];
        int count = hospitals.getAll(allHospitals, MAX_HOSPITALS);
        Hospital* nearest = NULL;
        int shortestTime = INFINITE_TIME;

        for (int i = 0; i < count; i++) {
            Hospital* hospital = allHospitals[i];
            if (hospital->hasFreeBed() && distances[hospital->place] < shortestTime) {
                nearest = hospital;
                shortestTime = distances[hospital->place];
            }
        }
        return nearest;
    }

    void sendAmbulanceAlongPath(Ambulance* ambulance, const int* path, int length) {
        if (length <= 0) return;
        int firstRoadTime = 0;
        if (length > 1) firstRoadTime = city.getRoadTime(path[0], path[1]);
        ambulance->startTrip(path, length, firstRoadTime);
    }

    bool moveOneMinute(Ambulance* ambulance) {
        if (ambulance->pathLength == 0) return true;
        if (ambulance->pathIndex >= ambulance->pathLength - 1) return true;

        ambulance->minutesLeft--;
        if (ambulance->minutesLeft <= 0) {
            ambulance->pathIndex++;
            ambulance->currentPlace = ambulance->path[ambulance->pathIndex];
            if (ambulance->pathIndex < ambulance->pathLength - 1) {
                int nextPlace = ambulance->path[ambulance->pathIndex + 1];
                ambulance->minutesLeft = city.getRoadTime(ambulance->currentPlace, nextPlace);
                ambulance->segmentTime = ambulance->minutesLeft;
            }
        }
        return ambulance->pathIndex >= ambulance->pathLength - 1;
    }

    void sendPatientToHospital(Ambulance* ambulance, Case* caseRecord) {
        int distances[MAX_PLACES];
        int previous[MAX_PLACES];
        city.shortestPaths(ambulance->currentPlace, distances, previous);

        Hospital* hospital = findNearestHospitalWithBed(distances);
        if (hospital == NULL) {
            if (ambulance->state != AMB_WAITING_FOR_BED)
                addLog("Ambulance " + to_string(ambulance->id) + " is waiting for a hospital bed");
            ambulance->state = AMB_WAITING_FOR_BED;
            return;
        }

        int path[MAX_PLACES];
        int pathLength = city.buildPath(previous, ambulance->currentPlace, hospital->place, path);
        if (pathLength == 0) {
            addLog("No route to hospital " + to_string(hospital->id));
            ambulance->state = AMB_WAITING_FOR_BED;
            return;
        }

        hospital->freeBeds--;
        caseRecord->hospitalId = hospital->id;
        caseRecord->status = CASE_TO_HOSPITAL;
        ambulance->state = AMB_TO_HOSPITAL;
        sendAmbulanceAlongPath(ambulance, path, pathLength);

        string hospitalName = city.getName(hospital->place);
        caseRecord->addEvent(clock, "Heading to " + hospitalName);
        addLog("Case " + to_string(caseRecord->id) + " is heading to " + hospitalName);
    }

    void pickUpPatient(Ambulance* ambulance, Case* caseRecord) {
        caseRecord->pickupTime = clock;
        caseRecord->waitedMinutes = clock - caseRecord->callTime;
        caseRecord->status = CASE_PICKED_UP;
        caseRecord->addEvent(clock, "Picked up by ambulance " + to_string(ambulance->id));
        addLog("Ambulance " + to_string(ambulance->id) + " picked up " + caseRecord->patientName);
        sendPatientToHospital(ambulance, caseRecord);
    }

    void completeDelivery(Ambulance* ambulance, Case* caseRecord) {
        caseRecord->status = CASE_DELIVERED;
        caseRecord->deliveredTime = clock;
        caseRecord->addEvent(clock, "Delivered to hospital " + to_string(caseRecord->hospitalId));
        addLog("Case " + to_string(caseRecord->id) + " arrived at the hospital");

        ambulance->state = AMB_FREE;
        ambulance->caseId = 0;
        ambulance->pathLength = 0;
        ambulance->pathIndex = 0;
        ambulance->minutesLeft = 0;
        ambulance->segmentTime = 0;
        freeAmbulances.insert(ambulance->id);
    }

    void moveAmbulances() {
        Ambulance* allAmbulances[MAX_AMBULANCES];
        int count = getAllAmbulances(allAmbulances);
        for (int i = 0; i < count; i++) {
            Ambulance* ambulance = allAmbulances[i];
            if (ambulance->state == AMB_FREE) continue;

            Case* caseRecord = cases.find(ambulance->caseId);
            if (caseRecord == NULL) continue;

            if (ambulance->state == AMB_TO_PATIENT) {
                if (moveOneMinute(ambulance)) pickUpPatient(ambulance, caseRecord);
            } else if (ambulance->state == AMB_TO_HOSPITAL) {
                if (moveOneMinute(ambulance)) completeDelivery(ambulance, caseRecord);
            } else if (ambulance->state == AMB_WAITING_FOR_BED) {
                sendPatientToHospital(ambulance, caseRecord);
            }
        }
    }

    void dispatchWaitingCases() {
        while (!waitingCases.isEmpty() && !freeAmbulances.isEmpty()) {
            Case* caseRecord;
            waitingCases.peek(caseRecord);

            int distances[MAX_PLACES];
            int previous[MAX_PLACES];
            city.shortestPaths(caseRecord->place, distances, previous);

            Ambulance* ambulance = findNearestFreeAmbulance(distances);
            if (ambulance == NULL || distances[ambulance->currentPlace] >= INFINITE_TIME) break;

            waitingCases.removeTop(caseRecord);
            freeAmbulances.remove(ambulance->id);
            caseRecord->status = CASE_AMBULANCE_ON_WAY;
            caseRecord->ambulanceId = ambulance->id;
            ambulance->state = AMB_TO_PATIENT;
            ambulance->caseId = caseRecord->id;

            int path[MAX_PLACES];
            int pathLength = city.buildPath(previous, caseRecord->place,
                                            ambulance->currentPlace, path);
            for (int left = 0, right = pathLength - 1; left < right; left++, right--) {
                int temporary = path[left];
                path[left] = path[right];
                path[right] = temporary;
            }
            sendAmbulanceAlongPath(ambulance, path, pathLength);

            int travelTime = distances[ambulance->currentPlace];
            caseRecord->addEvent(clock, "Ambulance " + to_string(ambulance->id) +
                                 " sent; travel time " + to_string(travelTime) + " minutes");
            addLog("Ambulance " + to_string(ambulance->id) +
                   " sent to case " + to_string(caseRecord->id));
        }
    }

    void clearAmbulanceAssignment(Ambulance* ambulance) {
        ambulance->state = AMB_FREE;
        ambulance->caseId = 0;
        ambulance->pathLength = 0;
        ambulance->pathIndex = 0;
        ambulance->minutesLeft = 0;
        ambulance->segmentTime = 0;
        freeAmbulances.insert(ambulance->id);
    }

    string cleanPatientName(const string& input) const {
        string name = input;
        while (!name.empty() && (name[0] == ' ' || name[0] == '\t')) name.erase(0, 1);
        while (!name.empty() && (name[name.size() - 1] == ' ' || name[name.size() - 1] == '\t'))
            name.erase(name.size() - 1, 1);
        for (int i = 0; i < (int)name.size(); i++)
            if (name[i] == ',') name[i] = ' ';
        return name;
    }

public:
    PulsePathSystem()
        : clock(0), nextCaseId(1), logCount(0), totalLogged(0) {}

    Graph& getCity() { return city; }
    const Graph& getCity() const { return city; }

    bool addHospital(int id, int place, int totalBeds, int freeBeds, string& error) {
        if (id <= 0) { error = "Hospital ID must be positive."; return false; }
        if (!city.isValidPlace(place)) { error = "Choose a valid hospital location."; return false; }
        if (totalBeds <= 0) { error = "Total beds must be greater than zero."; return false; }
        if (freeBeds < 0 || freeBeds > totalBeds) {
            error = "Free beds must be between zero and total beds.";
            return false;
        }
        if (hospitals.size() >= MAX_HOSPITALS) { error = "Hospital limit reached."; return false; }
        if (hospitals.find(id) != NULL) { error = "That hospital ID is already registered."; return false; }

        Hospital* hospital = new Hospital(id, place, totalBeds, freeBeds);
        if (!hospitals.insert(hospital)) {
            delete hospital;
            error = "Could not add hospital.";
            return false;
        }
        addLog("Hospital " + to_string(id) + " registered");
        return true;
    }

    bool addAmbulance(int id, int stationPlace, string& error) {
        if (id <= 0) { error = "Ambulance ID must be positive."; return false; }
        if (!city.isValidPlace(stationPlace)) { error = "Choose a valid ambulance station."; return false; }
        if (ambulances.size() >= MAX_AMBULANCES) { error = "Ambulance limit reached."; return false; }
        if (ambulances.find(id) != NULL) { error = "That ambulance ID is already registered."; return false; }

        Ambulance* ambulance = new Ambulance(id, stationPlace);
        if (!ambulances.insert(ambulance)) {
            delete ambulance;
            error = "Could not add ambulance.";
            return false;
        }
        freeAmbulances.insert(id);
        addLog("Ambulance " + to_string(id) + " registered");
        return true;
    }

    bool addEmergency(const string& patientName, int age, int severity, int place,
                      int& createdId, string& error) {
        string name = cleanPatientName(patientName);
        if (name.empty()) { error = "Enter the patient's name."; return false; }
        if (age < 0 || age > 120) { error = "Age must be between 0 and 120."; return false; }
        if (severity < 1 || severity > 3) { error = "Severity must be 1, 2, or 3."; return false; }
        if (!city.isValidPlace(place)) { error = "Choose a valid emergency location."; return false; }
        if (cases.size() >= MAX_CASES) { error = "Case limit reached."; return false; }

        Case* caseRecord = new Case(nextCaseId, name, age, severity, place, clock);
        if (!cases.insert(caseRecord)) {
            delete caseRecord;
            error = "Could not save this emergency.";
            return false;
        }
        nextCaseId++;
        createdId = caseRecord->id;
        caseRecord->addEvent(clock, "Emergency reported from " + city.getName(place));
        incomingCalls.addBack(caseRecord);
        addLog("New emergency " + to_string(caseRecord->id) + " registered");
        processDispatches();
        return true;
    }

    bool restoreCase(int id, const string& name, int age, int severity, int place,
                     int status, int callTime, int pickupTime, int deliveredTime,
                     int hospitalId, string& error) {
        if (id <= 0) { error = "Case ID must be positive."; return false; }
        if (cases.find(id) != NULL) { error = "Duplicate case ID."; return false; }
        if (cleanPatientName(name).empty()) { error = "Patient name is empty."; return false; }
        if (age < 0 || age > 120) { error = "Age must be between 0 and 120."; return false; }
        if (severity < 1 || severity > 3) { error = "Severity must be between 1 and 3."; return false; }
        if (!city.isValidPlace(place)) { error = "Unknown case location."; return false; }
        if (callTime < 0) { error = "Case time cannot be negative."; return false; }
        if (status != CASE_WAITING && status != CASE_DELIVERED &&
            status != CASE_DISCHARGED && status != CASE_CANCELLED) {
            error = "Unsupported saved case status.";
            return false;
        }
        if (status == CASE_DELIVERED && hospitals.find(hospitalId) == NULL) {
            error = "Delivered case references an unknown hospital.";
            return false;
        }

        Case* caseRecord = new Case(id, cleanPatientName(name), age, severity, place, callTime);
        caseRecord->status = status;
        caseRecord->pickupTime = pickupTime;
        caseRecord->deliveredTime = deliveredTime;
        if (status == CASE_DELIVERED || status == CASE_DISCHARGED)
            caseRecord->hospitalId = hospitalId;
        caseRecord->waitedMinutes = pickupTime >= 0 ? pickupTime - callTime : clock - callTime;
        if (caseRecord->waitedMinutes < 0) caseRecord->waitedMinutes = 0;
        caseRecord->addEvent(callTime, "Loaded from saved records");

        if (!cases.insert(caseRecord)) {
            delete caseRecord;
            error = "Could not load case record.";
            return false;
        }
        if (status == CASE_WAITING) waitingCases.add(caseRecord);
        if (id >= nextCaseId) nextCaseId = id + 1;
        return true;
    }

    void processDispatches() {
        moveIncomingCallsToHeap();
        dispatchWaitingCases();
    }

    void tick() {
        clock++;
        moveIncomingCallsToHeap();
        updateWaitingTimes();
        moveAmbulances();
        dispatchWaitingCases();
    }

    Case* findCase(int id) const { return cases.find(id); }
    Ambulance* findAmbulance(int id) const { return ambulances.find(id); }
    Hospital* findHospital(int id) const { return hospitals.find(id); }

    int getSortedCases(Case** output, int sortMode) const {
        int count = cases.getAll(output, MAX_CASES);
        mergeSortCases(output, count, sortMode);
        return count;
    }

    int getActiveCases(Case** output, int sortMode) const {
        Case* allCases[MAX_CASES];
        int count = getSortedCases(allCases, sortMode);
        int activeCount = 0;
        for (int i = 0; i < count; i++) {
            if (allCases[i]->status != CASE_DISCHARGED &&
                allCases[i]->status != CASE_CANCELLED) {
                output[activeCount] = allCases[i];
                activeCount++;
            }
        }
        return activeCount;
    }

    int getAllAmbulances(Ambulance** output) const {
        int count = ambulances.getAll(output, MAX_AMBULANCES);
        for (int i = 1; i < count; i++) {
            Ambulance* current = output[i];
            int position = i - 1;
            while (position >= 0 && output[position]->id > current->id) {
                output[position + 1] = output[position];
                position--;
            }
            output[position + 1] = current;
        }
        return count;
    }

    int getAllHospitals(Hospital** output) const {
        int count = hospitals.getAll(output, MAX_HOSPITALS);
        for (int i = 1; i < count; i++) {
            Hospital* current = output[i];
            int position = i - 1;
            while (position >= 0 && output[position]->id > current->id) {
                output[position + 1] = output[position];
                position--;
            }
            output[position + 1] = current;
        }
        return count;
    }

    bool removeCase(int id, bool& freedBed, int& freedHospitalId, string& error) {
        moveIncomingCallsToHeap();
        freedBed = false;
        freedHospitalId = 0;
        Case* caseRecord = cases.find(id);
        if (caseRecord == NULL) { error = "No case has that ID."; return false; }
        if (caseRecord->status == CASE_DISCHARGED || caseRecord->status == CASE_CANCELLED) {
            error = "This case is already closed.";
            return false;
        }

        if (caseRecord->status == CASE_WAITING) waitingCases.removeCase(id);
        if (caseRecord->ambulanceId != 0) {
            Ambulance* ambulance = ambulances.find(caseRecord->ambulanceId);
            if (ambulance != NULL && ambulance->caseId == id)
                clearAmbulanceAssignment(ambulance);
            caseRecord->ambulanceId = 0;
        }

        bool wasDelivered = caseRecord->status == CASE_DELIVERED;
        if ((wasDelivered || caseRecord->status == CASE_TO_HOSPITAL) &&
            caseRecord->hospitalId != 0) {
            Hospital* hospital = hospitals.find(caseRecord->hospitalId);
            if (hospital != NULL && hospital->freeBeds < hospital->totalBeds) {
                hospital->freeBeds++;
                freedBed = true;
                freedHospitalId = hospital->id;
            }
        }

        if (wasDelivered) {
            caseRecord->status = CASE_DISCHARGED;
            caseRecord->addEvent(clock, "Patient discharged");
            addLog("Case " + to_string(id) + " discharged");
        } else {
            caseRecord->status = CASE_CANCELLED;
            caseRecord->hospitalId = 0;
            caseRecord->addEvent(clock, "Emergency removed from active cases");
            addLog("Case " + to_string(id) + " cancelled");
        }

        if (freedBed) {
            Ambulance* allAmbulances[MAX_AMBULANCES];
            int count = getAllAmbulances(allAmbulances);
            for (int i = 0; i < count; i++) {
                Ambulance* ambulance = allAmbulances[i];
                if (ambulance->state == AMB_WAITING_FOR_BED) {
                    Case* waitingCase = cases.find(ambulance->caseId);
                    if (waitingCase != NULL) sendPatientToHospital(ambulance, waitingCase);
                }
            }
        }
        dispatchWaitingCases();
        return true;
    }

    bool cancelCase(int id, string& error) {
        moveIncomingCallsToHeap();
        Case* caseRecord = cases.find(id);
        if (caseRecord == NULL) { error = "No case has that ID."; return false; }
        if (caseRecord->status != CASE_WAITING) {
            error = "Only a waiting case can be cancelled.";
            return false;
        }
        waitingCases.removeCase(id);
        caseRecord->status = CASE_CANCELLED;
        caseRecord->addEvent(clock, "Case cancelled");
        addLog("Case " + to_string(id) + " cancelled");
        return true;
    }

    bool updateCase(int id, const string& name, int age, int severity, string& error) {
        moveIncomingCallsToHeap();
        Case* caseRecord = cases.find(id);
        if (caseRecord == NULL) { error = "No case has that ID."; return false; }
        string cleanName = cleanPatientName(name);
        if (cleanName.empty()) { error = "Enter the patient's name."; return false; }
        if (age < 0 || age > 120) { error = "Age must be between 0 and 120."; return false; }
        if (severity < 1 || severity > 3) { error = "Severity must be 1, 2, or 3."; return false; }
        if (severity != caseRecord->severity && caseRecord->status != CASE_WAITING) {
            error = "Severity can only be changed while a case is waiting.";
            return false;
        }

        if (severity != caseRecord->severity) {
            waitingCases.removeCase(id);
            caseRecord->severity = severity;
            waitingCases.add(caseRecord);
        }
        caseRecord->patientName = cleanName;
        caseRecord->age = age;
        caseRecord->addEvent(clock, "Patient details updated");
        addLog("Case " + to_string(id) + " updated");
        return true;
    }

    int getClock() const { return clock; }
    void setClock(int minutes) { if (minutes >= 0) clock = minutes; }
    int getCaseCount() const { return cases.size(); }
    int getAmbulanceCount() const { return ambulances.size(); }
    int getHospitalCount() const { return hospitals.size(); }
    int getWaitingCount() const { return waitingCases.size() + incomingCalls.size(); }
    int getFreeAmbulanceCount() const { return freeAmbulances.size(); }
    int getLogCount() const { return logCount; }
    int getTotalLogged() const { return totalLogged; }

    string getLogLine(int index) const {
        if (index < 0 || index >= logCount) return "";
        return eventLog[index];
    }

    double averageResponseTime() const {
        Case* allCases[MAX_CASES];
        int count = cases.getAll(allCases, MAX_CASES);
        int responseTotal = 0;
        int completedResponses = 0;
        for (int i = 0; i < count; i++) {
            if (allCases[i]->pickupTime >= 0) {
                responseTotal += allCases[i]->responseTime();
                completedResponses++;
            }
        }
        if (completedResponses == 0) return 0.0;
        return (double)responseTotal / completedResponses;
    }
};
