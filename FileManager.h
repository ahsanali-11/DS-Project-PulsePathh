#pragma once

#include "System.h"
#include <fstream>
#include <sstream>

class FileManager {
private:
    string folder;
    string messages;

    string trim(const string& text) const {
        int first = 0;
        int last = (int)text.size() - 1;
        while (first <= last && (text[first] == ' ' || text[first] == '\t' ||
                                 text[first] == '\r' || text[first] == '\n'))
            first++;
        while (last >= first && (text[last] == ' ' || text[last] == '\t' ||
                                 text[last] == '\r' || text[last] == '\n'))
            last--;
        if (first > last) return "";
        return text.substr(first, last - first + 1);
    }

    bool parseInteger(const string& text, int& value) const {
        string number = trim(text);
        if (number.empty()) return false;
        int position = 0;
        bool negative = false;
        if (number[0] == '-') {
            negative = true;
            position = 1;
            if (number.size() == 1) return false;
        }

        int result = 0;
        for (; position < (int)number.size(); position++) {
            if (number[position] < '0' || number[position] > '9') return false;
            result = result * 10 + number[position] - '0';
        }
        value = negative ? -result : result;
        return true;
    }

    int splitCsv(const string& line, string* fields, int maximum) const {
        int fieldCount = 0;
        int start = 0;
        while (true) {
            size_t comma = line.find(',', start);
            string value;
            if (comma == string::npos) value = line.substr(start);
            else value = line.substr(start, comma - start);
            if (fieldCount < maximum) fields[fieldCount] = trim(value);
            fieldCount++;
            if (comma == string::npos) break;
            start = (int)comma + 1;
        }
        return fieldCount;
    }

    void addMessage(const string& message) {
        messages += message + "\n";
    }

    string lineLabel(const string& file, int lineNumber) const {
        return file + " line " + to_string(lineNumber) + ": ";
    }

    bool isCommentOrEmpty(const string& line) const {
        return line.empty() || line[0] == '#';
    }

    bool loadMap(PulsePathSystem& system) {
        ifstream file((folder + "map.txt").c_str());
        if (!file) {
            addMessage("map.txt could not be opened.");
            return false;
        }

        Graph& city = system.getCity();
        string line;
        int lineNumber = 0;
        while (getline(file, line)) {
            lineNumber++;
            line = trim(line);
            if (isCommentOrEmpty(line)) continue;

            istringstream words(line);
            string kind;
            words >> kind;
            if (kind == "PLACE") {
                string name;
                string extra;
                int x;
                int y;
                if (!(words >> name >> x >> y) || (words >> extra)) {
                    addMessage(lineLabel("map.txt", lineNumber) + "expected PLACE name x y");
                } else if (city.addPlace(name, x, y) < 0) {
                    addMessage(lineLabel("map.txt", lineNumber) + "duplicate place or map is full");
                }
            } else if (kind == "ROAD") {
                string firstName;
                string secondName;
                string extra;
                int minutes;
                if (!(words >> firstName >> secondName >> minutes) || (words >> extra)) {
                    addMessage(lineLabel("map.txt", lineNumber) + "expected ROAD placeA placeB minutes");
                    continue;
                }
                int first = city.findPlace(firstName);
                int second = city.findPlace(secondName);
                if (first < 0 || second < 0)
                    addMessage(lineLabel("map.txt", lineNumber) + "unknown place in road");
                else if (!city.addRoad(first, second, minutes))
                    addMessage(lineLabel("map.txt", lineNumber) + "invalid or duplicate road");
            } else {
                addMessage(lineLabel("map.txt", lineNumber) + "unknown map command");
            }
        }

        if (city.getPlaceCount() == 0) {
            addMessage("map.txt contains no usable places.");
            return false;
        }
        return true;
    }

    bool loadHospitals(PulsePathSystem& system) {
        ifstream file((folder + "hospitals.csv").c_str());
        if (!file) {
            addMessage("hospitals.csv could not be opened.");
            return false;
        }

        string line;
        int lineNumber = 0;
        while (getline(file, line)) {
            lineNumber++;
            line = trim(line);
            if (isCommentOrEmpty(line)) continue;

            string fields[4];
            int count = splitCsv(line, fields, 4);
            int id;
            int totalBeds;
            int freeBeds;
            if (count != 4 || !parseInteger(fields[0], id) ||
                !parseInteger(fields[2], totalBeds) || !parseInteger(fields[3], freeBeds)) {
                addMessage(lineLabel("hospitals.csv", lineNumber) + "invalid hospital row");
                continue;
            }

            int place = system.getCity().findPlace(fields[1]);
            string error;
            if (!system.addHospital(id, place, totalBeds, freeBeds, error))
                addMessage(lineLabel("hospitals.csv", lineNumber) + error);
        }
        return true;
    }

    bool loadAmbulances(PulsePathSystem& system) {
        ifstream file((folder + "ambulances.csv").c_str());
        if (!file) {
            addMessage("ambulances.csv could not be opened.");
            return false;
        }

        string line;
        int lineNumber = 0;
        while (getline(file, line)) {
            lineNumber++;
            line = trim(line);
            if (isCommentOrEmpty(line)) continue;

            string fields[2];
            int id;
            if (splitCsv(line, fields, 2) != 2 || !parseInteger(fields[0], id)) {
                addMessage(lineLabel("ambulances.csv", lineNumber) + "invalid ambulance row");
                continue;
            }

            int place = system.getCity().findPlace(fields[1]);
            string error;
            if (!system.addAmbulance(id, place, error))
                addMessage(lineLabel("ambulances.csv", lineNumber) + error);
        }
        return true;
    }

    bool loadCases(PulsePathSystem& system) {
        ifstream file((folder + "cases_log.csv").c_str());
        if (!file) {
            addMessage("cases_log.csv is missing; starting without saved cases.");
            return true;
        }

        string line;
        int lineNumber = 0;
        while (getline(file, line)) {
            lineNumber++;
            line = trim(line);
            if (isCommentOrEmpty(line)) continue;

            string fields[10];
            int count = splitCsv(line, fields, 10);
            if (fields[0] == "clock") {
                int savedClock;
                if (count == 2 && parseInteger(fields[1], savedClock) && savedClock >= 0)
                    system.setClock(savedClock);
                else
                    addMessage(lineLabel("cases_log.csv", lineNumber) + "invalid clock value");
                continue;
            }

            int id;
            int age;
            int severity;
            int callTime;
            int pickupTime;
            int deliveredTime;
            int hospitalId;
            if (count != 10 || !parseInteger(fields[0], id) ||
                !parseInteger(fields[2], age) || !parseInteger(fields[3], severity) ||
                !parseInteger(fields[6], callTime) || !parseInteger(fields[7], pickupTime) ||
                !parseInteger(fields[8], deliveredTime) || !parseInteger(fields[9], hospitalId)) {
                addMessage(lineLabel("cases_log.csv", lineNumber) + "invalid case row");
                continue;
            }

            int status;
            if (fields[5] == "WAITING") status = CASE_WAITING;
            else if (fields[5] == "DELIVERED") status = CASE_DELIVERED;
            else if (fields[5] == "DISCHARGED") status = CASE_DISCHARGED;
            else if (fields[5] == "CANCELLED") status = CASE_CANCELLED;
            else {
                addMessage(lineLabel("cases_log.csv", lineNumber) + "unknown case status");
                continue;
            }

            int place = system.getCity().findPlace(fields[4]);
            string error;
            if (!system.restoreCase(id, fields[1], age, severity, place, status,
                                    callTime, pickupTime, deliveredTime, hospitalId, error))
                addMessage(lineLabel("cases_log.csv", lineNumber) + error);
        }
        return true;
    }

public:
    FileManager(const string& dataFolder) : folder(dataFolder) {}

    bool loadAll(PulsePathSystem& system) {
        messages = "";
        if (!loadMap(system)) return false;
        if (!loadHospitals(system)) return false;
        if (!loadAmbulances(system)) return false;
        if (!loadCases(system)) return false;
        system.processDispatches();
        return true;
    }

    int loadDemoCases(PulsePathSystem& system) {
        ifstream file((folder + "demo_cases.txt").c_str());
        if (!file) {
            addMessage("demo_cases.txt could not be opened.");
            return 0;
        }

        string line;
        int lineNumber = 0;
        int added = 0;
        while (getline(file, line)) {
            lineNumber++;
            line = trim(line);
            if (isCommentOrEmpty(line)) continue;

            string fields[4];
            int age;
            int severity;
            if (splitCsv(line, fields, 4) != 4 ||
                !parseInteger(fields[1], age) || !parseInteger(fields[2], severity)) {
                addMessage(lineLabel("demo_cases.txt", lineNumber) + "invalid demo row");
                continue;
            }

            int place = system.getCity().findPlace(fields[3]);
            int createdId;
            string error;
            if (system.addEmergency(fields[0], age, severity, place, createdId, error))
                added++;
            else
                addMessage(lineLabel("demo_cases.txt", lineNumber) + error);
        }
        system.processDispatches();
        return added;
    }

    bool saveAll(PulsePathSystem& system) {
        messages = "";
        bool saved = true;

        ofstream mapFile((folder + "map.txt").c_str());
        if (!mapFile) {
            addMessage("Could not save map.txt.");
            saved = false;
        } else {
            Graph& city = system.getCity();
            mapFile << "# PLACE name x y | ROAD placeA placeB minutes\n";
            for (int place = 0; place < city.getPlaceCount(); place++)
                mapFile << "PLACE " << city.getName(place) << " "
                        << city.getX(place) << " " << city.getY(place) << "\n";
            for (int place = 0; place < city.getPlaceCount(); place++) {
                int neighbours[MAX_PLACES];
                int minutes[MAX_PLACES];
                int count = city.getNeighbours(place, neighbours, minutes);
                for (int i = 0; i < count; i++) {
                    if (neighbours[i] > place)
                        mapFile << "ROAD " << city.getName(place) << " "
                                << city.getName(neighbours[i]) << " "
                                << minutes[i] << "\n";
                }
            }
        }

        ofstream hospitalFile((folder + "hospitals.csv").c_str());
        if (!hospitalFile) {
            addMessage("Could not save hospitals.csv.");
            saved = false;
        } else {
            Hospital* allHospitals[MAX_HOSPITALS];
            Case* allCases[MAX_CASES];
            int hospitalCount = system.getAllHospitals(allHospitals);
            int caseCount = system.getSortedCases(allCases, SORT_BY_ID);
            hospitalFile << "# id,place,totalBeds,freeBeds\n";
            for (int i = 0; i < hospitalCount; i++) {
                int freeBeds = allHospitals[i]->freeBeds;
                for (int j = 0; j < caseCount; j++) {
                    if (allCases[j]->status == CASE_TO_HOSPITAL &&
                        allCases[j]->hospitalId == allHospitals[i]->id)
                        freeBeds++;
                }
                hospitalFile << allHospitals[i]->id << ","
                             << system.getCity().getName(allHospitals[i]->place) << ","
                             << allHospitals[i]->totalBeds << "," << freeBeds << "\n";
            }
        }

        ofstream ambulanceFile((folder + "ambulances.csv").c_str());
        if (!ambulanceFile) {
            addMessage("Could not save ambulances.csv.");
            saved = false;
        } else {
            Ambulance* allAmbulances[MAX_AMBULANCES];
            int count = system.getAllAmbulances(allAmbulances);
            ambulanceFile << "# id,stationPlace\n";
            for (int i = 0; i < count; i++)
                ambulanceFile << allAmbulances[i]->id << ","
                              << system.getCity().getName(allAmbulances[i]->stationPlace) << "\n";
        }

        ofstream caseFile((folder + "cases_log.csv").c_str());
        if (!caseFile) {
            addMessage("Could not save cases_log.csv.");
            saved = false;
        } else {
            Case* allCases[MAX_CASES];
            int count = system.getSortedCases(allCases, SORT_BY_ID);
            caseFile << "# id,name,age,severity,place,status,callTime,pickupTime,deliveredTime,hospitalId\n";
            caseFile << "clock," << system.getClock() << "\n";
            for (int i = 0; i < count; i++) {
                Case* caseRecord = allCases[i];
                string status;
                int pickupTime = caseRecord->pickupTime;
                int deliveredTime = caseRecord->deliveredTime;
                int hospitalId = caseRecord->hospitalId;

                if (caseRecord->status == CASE_DELIVERED) status = "DELIVERED";
                else if (caseRecord->status == CASE_DISCHARGED) status = "DISCHARGED";
                else if (caseRecord->status == CASE_CANCELLED) status = "CANCELLED";
                else {
                    status = "WAITING";
                    pickupTime = -1;
                    deliveredTime = -1;
                    hospitalId = 0;
                }
                caseFile << caseRecord->id << "," << caseRecord->patientName << ","
                         << caseRecord->age << "," << caseRecord->severity << ","
                         << system.getCity().getName(caseRecord->place) << "," << status << ","
                         << caseRecord->callTime << "," << pickupTime << ","
                         << deliveredTime << "," << hospitalId << "\n";
            }
        }
        return saved;
    }

    string getMessages() const { return messages; }
};
