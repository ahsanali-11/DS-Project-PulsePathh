#pragma once
#include <fstream>
#include <sstream>
#include <string>
#include "Dispatcher.h"
#include "Helpers.h"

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
