#include "System.h"

#include <cstdlib>
#include <iostream>

void expect(bool condition, const char* message) {
    if (condition) return;
    cerr << "Test failed: " << message << "\n";
    exit(1);
}

int main() {
    PulsePathSystem system;
    Graph& city = system.getCity();
    int station = city.addPlace("Station", 0, 0);
    int patientArea = city.addPlace("PatientArea", 10, 0);
    int hospitalArea = city.addPlace("HospitalArea", 20, 0);
    expect(station == 0 && patientArea == 1 && hospitalArea == 2,
           "city places receive increasing indexes");
    expect(city.addRoad(station, patientArea, 4), "add first road");
    expect(city.addRoad(patientArea, hospitalArea, 2), "add second road");
    expect(city.addRoad(station, hospitalArea, 10), "add direct road");

    int distances[MAX_PLACES];
    int previous[MAX_PLACES];
    city.shortestPaths(station, distances, previous);
    expect(distances[hospitalArea] == 6, "Dijkstra finds the shorter connected route");
    int path[MAX_PLACES];
    int pathLength = city.buildPath(previous, station, hospitalArea, path);
    expect(pathLength == 3, "route contains all three places");
    expect(path[0] == station && path[1] == patientArea && path[2] == hospitalArea,
           "route order is correct");

    string error;
    expect(system.addHospital(1, hospitalArea, 2, 2, error), "register hospital");
    expect(system.addAmbulance(1, station, error), "register ambulance");

    int firstCaseId = 0;
    int secondCaseId = 0;
    expect(system.addEmergency("Lower priority", 30, 1, patientArea, firstCaseId, error),
           "register first case");
    expect(system.addEmergency("High priority", 40, 3, hospitalArea, secondCaseId, error),
           "register second case");
    expect(firstCaseId != secondCaseId, "case IDs are unique");

    Case* sorted[MAX_CASES];
    expect(system.getSortedCases(sorted, SORT_BY_SEVERITY) == 2, "sort all cases");
    expect(sorted[0]->id == secondCaseId, "severity sorting puts the urgent case first");
    expect(system.findCase(firstCaseId) != NULL, "hash search finds the case by ID");

    for (int minute = 0; minute < 4; minute++) system.tick();
    expect(system.findCase(firstCaseId)->status == CASE_TO_HOSPITAL,
           "ambulance reaches the case and starts hospital trip");
    expect(system.findCase(firstCaseId)->pickupTime == 4, "pickup time is recorded");
    for (int minute = 0; minute < 2; minute++) system.tick();
    expect(system.findCase(firstCaseId)->status == CASE_DELIVERED, "patient arrives at hospital");
    expect(system.getFreeAmbulanceCount() == 0, "freed ambulance is reassigned to the next case");
    expect(system.findCase(secondCaseId)->status == CASE_AMBULANCE_ON_WAY,
           "waiting case gets the ambulance");

    bool freedBed = false;
    int freedHospital = 0;
    expect(system.removeCase(firstCaseId, freedBed, freedHospital, error), "discharge delivered case");
    expect(freedBed && freedHospital == 1, "discharge releases hospital bed");
    expect(system.findCase(firstCaseId)->status == CASE_DISCHARGED, "case is marked discharged");
    expect(system.findHospital(1)->freeBeds == 2, "released bed is counted as free");

    expect(system.removeCase(secondCaseId, freedBed, freedHospital, error), "cancel active case");
    expect(system.findCase(secondCaseId)->status == CASE_CANCELLED, "active case is marked cancelled");

    TimelineList timeline;
    timeline.add("Call received");
    timeline.add("Unit dispatched");
    expect(timeline.size() == 2, "timeline stores events in a linked list");
    expect(timeline.getFirst()->text == "Call received", "timeline starts with first event");
    expect(timeline.getFirst()->next->text == "Unit dispatched",
           "timeline keeps events in order");
    return 0;
}
