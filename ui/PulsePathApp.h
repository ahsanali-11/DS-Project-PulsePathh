#pragma once
#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include "../FileManager.h"

using namespace std;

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
inline void setRoundedRectangle(sf::ConvexShape& shape, sf::Vector2f position,
                                sf::Vector2f size, float radius) {
    radius = min(radius, min(size.x, size.y) * 0.5f);
    const float centersX[4] = { radius, size.x - radius, size.x - radius, radius };
    const float centersY[4] = { radius, radius, size.y - radius, size.y - radius };
    const float starts[4] = { 180.0f, 270.0f, 0.0f, 90.0f };
    shape.setPointCount(20);
    for (int corner = 0; corner < 4; corner++) {
        for (int step = 0; step < 5; step++) {
            float angle = (starts[corner] + 22.5f * step) * 3.14159265f / 180.0f;
            shape.setPoint(corner * 5 + step, {
                centersX[corner] + cos(angle) * radius,
                centersY[corner] + sin(angle) * radius
            });
        }
    }
    shape.setPosition(position);
}

class Button {
private:
    sf::ConvexShape box;
    sf::Vector2f position;
    sf::Vector2f size;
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
        : label("", font, fontSize),
          position(x, y), size(w, h),
          baseColor(50, 90, 150), hoverColor(75, 125, 200), borderColor(130, 170, 220), hovered(false) {
        setRoundedRectangle(box, position, size, 9.0f);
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
        label.setPosition({position.x + (size.x - bounds.width) / 2 - bounds.left,
                           position.y + (size.y - bounds.height) / 2 - bounds.top});
    }

    bool contains(float x, float y) const { return box.getGlobalBounds().contains({x, y}); }

    void draw(sf::RenderWindow& window) {
        window.draw(box);
        window.draw(label);
    }
};

enum ButtonId { BTN_START, BTN_ADD, BTN_DEMO, BTN_REMOVE, BTN_RECORDS, BTN_SPEED, BUTTON_COUNT };
enum ScreenMode { MODE_HOME, MODE_BROWSE, MODE_ADD_FORM, MODE_RECORDS };

// ---------------------------------------------------------------------
// The application
// ---------------------------------------------------------------------
class PulsePathApp {
private:
    sf::RenderWindow window;
    sf::View view;
    sf::Font font;
    PulsePathSystem* engine;
    FileManager files;
    Button* buttons[BUTTON_COUNT];
    Button* enterButton;
    Button* exitButton;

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

    static bool textToInt(const string& text, int& value) {
        if (text.empty()) return false;
        int result = 0;
        for (int i = 0; i < (int)text.size(); i++) {
            if (text[i] < '0' || text[i] > '9') return false;
            result = result * 10 + text[i] - '0';
        }
        value = result;
        return true;
    }

    static sf::VideoMode chooseInitialVideoMode() {
        sf::VideoMode desktop = sf::VideoMode::getDesktopMode();
        unsigned int maxW = (desktop.width * 92) / 100;
        unsigned int maxH = (desktop.height * 88) / 100;
        unsigned int w = (unsigned int)WINDOW_W;
        unsigned int h = (unsigned int)WINDOW_H;
        if (w > maxW || h > maxH) {
            float scaleW = (float)maxW / (float)WINDOW_W;
            float scaleH = (float)maxH / (float)WINDOW_H;
            float s = (scaleW < scaleH) ? scaleW : scaleH;
            w = (unsigned int)((float)WINDOW_W * s);
            h = (unsigned int)((float)WINDOW_H * s);
        }
        return sf::VideoMode(w, h);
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
        sf::Text t(text, font, size);
        t.setFillColor(color);
        t.setPosition({x, y});
        window.draw(t);
    }

    void drawHome() {
        window.clear(sf::Color(13, 19, 31));

        sf::RectangleShape topGlow({1200.0f, 5.0f});
        topGlow.setFillColor(sf::Color(46, 187, 165));
        window.draw(topGlow);

        sf::CircleShape mark(15.0f);
        mark.setPosition({65.0f, 43.0f});
        mark.setFillColor(sf::Color(43, 187, 164));
        window.draw(mark);
        sf::RectangleShape crossH({17.0f, 5.0f});
        crossH.setPosition({72.0f, 53.0f});
        crossH.setFillColor(sf::Color::White);
        window.draw(crossH);
        sf::RectangleShape crossV({5.0f, 17.0f});
        crossV.setPosition({78.0f, 47.0f});
        crossV.setFillColor(sf::Color::White);
        window.draw(crossV);
        drawText("PULSEPATH", 108.0f, 50.0f, 19, sf::Color(230, 239, 247));
        drawText("EMERGENCY RESPONSE PLATFORM", 108.0f, 76.0f, 10, sf::Color(130, 153, 177));

        drawText("Care starts with", 72.0f, 170.0f, 22, sf::Color(159, 180, 202));
        drawText("a faster response.", 72.0f, 207.0f, 46, sf::Color(244, 248, 252));
        drawText("Coordinate emergency calls, ambulance routes,", 74.0f, 286.0f, 15, sf::Color(167, 182, 199));
        drawText("and hospital capacity in one clear workspace.", 74.0f, 311.0f, 15, sf::Color(167, 182, 199));
        drawText("Select a location, report a case, and follow", 74.0f, 362.0f, 14, sf::Color(129, 151, 174));
        drawText("the live dispatch simulation as it unfolds.", 74.0f, 385.0f, 14, sf::Color(129, 151, 174));

        sf::ConvexShape networkCard;
        setRoundedRectangle(networkCard, {690.0f, 142.0f}, {440.0f, 430.0f}, 18.0f);
        networkCard.setFillColor(sf::Color(22, 32, 48));
        networkCard.setOutlineThickness(1.0f);
        networkCard.setOutlineColor(sf::Color(50, 73, 91));
        window.draw(networkCard);
        drawText("RESPONSE NETWORK", 720.0f, 170.0f, 12, sf::Color(83, 207, 183));
        drawText("Connected care, at a glance", 720.0f, 198.0f, 21, sf::Color(231, 239, 247));

        const sf::Vector2f points[] = {
            {752.0f, 305.0f}, {865.0f, 270.0f}, {995.0f, 315.0f}, {810.0f, 405.0f}, {946.0f, 425.0f}, {1055.0f, 385.0f}
        };
        const int roads[][2] = { {0, 1}, {1, 2}, {0, 3}, {1, 3}, {1, 4}, {2, 4}, {2, 5}, {3, 4}, {4, 5} };
        for (int i = 0; i < 9; i++)
            drawThickLine(points[roads[i][0]], points[roads[i][1]],
                          3.0f, sf::Color(52, 74, 91));
        drawThickLine(points[0], points[1], 4.0f, sf::Color(51, 190, 166));
        drawThickLine(points[1], points[4], 4.0f, sf::Color(76, 158, 224));

        for (int i = 0; i < 6; i++) {
            sf::CircleShape node(8.0f);
            node.setOrigin({8.0f, 8.0f});
            node.setPosition(points[i]);
            node.setFillColor(i == 2 ? sf::Color(239, 112, 119) : sf::Color(78, 202, 177));
            node.setOutlineThickness(3.0f);
            node.setOutlineColor(sf::Color(35, 54, 69));
            window.draw(node);
        }
        drawText("AMBULANCE", 722.0f, 474.0f, 10, sf::Color(116, 154, 179));
        drawText("CASES", 833.0f, 474.0f, 10, sf::Color(116, 154, 179));
        drawText("HOSPITALS", 941.0f, 474.0f, 10, sf::Color(116, 154, 179));
        drawText(to_string(engine->getAmbulanceCount()), 722.0f, 493.0f, 20, sf::Color(234, 242, 248));
        drawText(to_string(engine->getCaseCount()), 833.0f, 493.0f, 20, sf::Color(234, 242, 248));
        Hospital* hospitals[MAX_HOSPITALS];
        drawText(to_string(engine->getAllHospitals(hospitals)), 941.0f, 493.0f, 20, sf::Color(234, 242, 248));

        drawText("READY WHEN YOU ARE", 75.0f, 473.0f, 10, sf::Color(104, 194, 179));
        enterButton->draw(window);
        exitButton->draw(window);
        drawText("Your local data is loaded automatically and saved as you work.", 74.0f, 615.0f, 12, sf::Color(120, 139, 158));
        drawText("PULSEPATH  /  DISPATCH SIMULATION", 72.0f, 748.0f, 10, sf::Color(91, 109, 128));
        drawText("A clearer path to care.", 954.0f, 748.0f, 10, sf::Color(91, 109, 128));
    }

    void drawThickLine(sf::Vector2f a, sf::Vector2f b, float thickness, sf::Color color) {
        float dx = b.x - a.x;
        float dy = b.y - a.y;
        float len = sqrt(dx * dx + dy * dy);
        if (len < 0.5f) return;
        sf::RectangleShape seg(sf::Vector2f(len, thickness));
        seg.setOrigin({0.0f, thickness * 0.5f});
        seg.setPosition(a);
        seg.setRotation(atan2(dy, dx) * 180.0f / 3.14159265f);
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
        const float wheelOffsets[2] = { -7.0f, 7.0f };
        for (int i = 0; i < 2; i++) {
            float wx = wheelOffsets[i];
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
        sf::ConvexShape card;
        setRoundedRectangle(card, {x, y}, {w, h}, 10.0f);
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
            sf::RectangleShape rmBtn(sf::Vector2f(rmRect.width, rmRect.height));
            rmBtn.setPosition(rmRect.left, rmRect.top);
            rmBtn.setFillColor(rmHover ? sf::Color(200, 55, 65) : sf::Color(95, 42, 48));
            rmBtn.setOutlineThickness(1.0f);
            rmBtn.setOutlineColor(rmHover ? sf::Color::White : sf::Color(175, 85, 95));
            window.draw(rmBtn);
            drawText("X", rmRect.left + 8.0f, rmRect.top + 1.0f, 11, sf::Color::White);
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
    sf::FloatRect recordsCloseRect() const { return sf::FloatRect(940.0f, 92.0f, 95.0f, 30.0f); }
    sf::FloatRect recordsDischargeRect(int row) const {
        float y = 180.0f + (float)row * 30.0f;
        return sf::FloatRect(930.0f, y + 3.0f, 95.0f, 22.0f);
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
    sf::FloatRect formPlacePrevRect() const { return sf::FloatRect(470.0f, formTopY() + 45.0f, 28.0f, 26.0f); }
    sf::FloatRect formPlaceNextRect() const { return sf::FloatRect(692.0f, formTopY() + 45.0f, 28.0f, 26.0f); }
    sf::FloatRect formFieldRect(int i) const {
        return sf::FloatRect(470.0f, formTopY() + 85.0f + (float)i * 40.0f, 250.0f, 26.0f);
    }
    float formSeverityY() const { return formTopY() + 168.0f; }
    sf::FloatRect formSeverityRect(int idx) const {
        return sf::FloatRect(470.0f + (float)idx * 64.0f, formSeverityY(), 58.0f, 26.0f);
    }
    sf::FloatRect formSubmitRect() const {
        return sf::FloatRect(470.0f, formTopY() + formBoxHeight() - 48.0f, 135.0f, 32.0f);
    }
    sf::FloatRect formCancelRect() const {
        return sf::FloatRect(615.0f, formTopY() + formBoxHeight() - 48.0f, 105.0f, 32.0f);
    }

    void drawModalButton(const sf::FloatRect& r, const string& text, sf::Color fill, sf::Color border) {
        bool hov = r.contains(mousePos);
        sf::RectangleShape b(sf::Vector2f(r.width, r.height));
        b.setPosition(r.left, r.top);
        b.setFillColor(fill);
        b.setOutlineThickness(hov ? 2.0f : 1.0f);
        b.setOutlineColor(hov ? sf::Color::White : border);
        window.draw(b);

        sf::Text t(text, font, 13);
        t.setFillColor(sf::Color::White);
        sf::FloatRect tb = t.getLocalBounds();
        t.setPosition({r.left + (r.width - tb.width) * 0.5f - tb.left,
                       r.top + (r.height - tb.height) * 0.5f - tb.top});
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
            drawText(formLabels[i], 312.0f, r.top + 4.0f, 14, sf::Color(175, 188, 210));
            sf::RectangleShape field(sf::Vector2f(r.width, r.height));
            field.setPosition(r.left, r.top);
            field.setFillColor(sf::Color(20, 24, 34));
            field.setOutlineThickness(i == activeField ? 2.0f : 1.0f);
            field.setOutlineColor(i == activeField ? sf::Color(80, 220, 120) : sf::Color(90, 100, 120));
            window.draw(field);
            drawText(formValues[i] + (i == activeField ? "_" : ""), r.left + 8.0f, r.top + 4.0f, 14, sf::Color::White);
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
        bool ok = engine->addEmergency(formValues[0], age, severity, formPlace, newId, error);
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
        if (mode == MODE_HOME) {
            enterButton->setHovered(enterButton->contains(x, y));
            exitButton->setHovered(exitButton->contains(x, y));
            return;
        }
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

    void handleHomeClick(float x, float y) {
        if (enterButton->contains(x, y)) {
            mode = MODE_BROWSE;
            return;
        }
        if (exitButton->contains(x, y)) {
            autoSave();
            window.close();
        }
    }

public:
    PulsePathApp()
        : window(chooseInitialVideoMode(), "PulsePath - Emergency Dispatch"),
          engine(new PulsePathSystem()), files("data/"), enterButton(nullptr), exitButton(nullptr),
          running(false), speedIndex(0),
          selectedPlace(-1), hoveredPlace(-1), selectedCase(0), hoveredCaseRow(-1),
          hoveredRemoveRow(-1), caseScroll(0), recordsScroll(0), mode(MODE_HOME), formFieldCount(0),
          activeField(0), formPlace(0), formSeverity(0) {
        for (int i = 0; i < BUTTON_COUNT; i++) buttons[i] = nullptr;
        window.setFramerateLimit(60);
        updateView(window.getSize().x, window.getSize().y);
    }

    ~PulsePathApp() {
        delete engine;
        for (int i = 0; i < BUTTON_COUNT; i++) delete buttons[i];
        delete enterButton;
        delete exitButton;
    }

    bool start() {
        const char* fontPaths[] = {
            "data/font.ttf", "C:/Windows/Fonts/arial.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
            "/System/Library/Fonts/Supplemental/Arial.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf"
        };
        bool fontLoaded = false;
        for (int i = 0; i < 5 && !fontLoaded; i++) fontLoaded = font.loadFromFile(fontPaths[i]);
        if (!fontLoaded) {
            cout << "No font found. Copy any .ttf file to data/font.ttf\n";
            return false;
        }

        const char* names[BUTTON_COUNT] = { "Start", "+ Add", "Demo", "Remove", "Records", "Speed 1x" };
        for (int i = 0; i < BUTTON_COUNT; i++)
            buttons[i] = new Button(names[i], 10.0f + (float)i * 132.0f, 622.0f, 124.0f, 36.0f, font, 14);
        enterButton = new Button("Open dispatch center", 74.0f, 505.0f, 292.0f, 58.0f, font, 17);
        enterButton->setColors(sf::Color(38, 158, 136), sf::Color(48, 184, 158), sf::Color(98, 221, 193));
        exitButton = new Button("Exit", 382.0f, 505.0f, 128.0f, 58.0f, font, 16);
        exitButton->setColors(sf::Color(34, 45, 61), sf::Color(48, 62, 80), sf::Color(80, 99, 120));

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
            sf::Event event;
            while (window.pollEvent(event)) {
                if (event.type == sf::Event::Closed) {
                    autoSave();
                    window.close();
                } else if (event.type == sf::Event::Resized) {
                    updateView(event.size.width, event.size.height);
                } else if (event.type == sf::Event::MouseMoved) {
                    sf::Vector2f worldPos = window.mapPixelToCoords(
                        sf::Vector2i(event.mouseMove.x, event.mouseMove.y));
                    updateHover(worldPos.x, worldPos.y);
                } else if (event.type == sf::Event::MouseButtonPressed) {
                    if (event.mouseButton.button == sf::Mouse::Left) {
                        sf::Vector2f worldPos = window.mapPixelToCoords(
                            sf::Vector2i(event.mouseButton.x, event.mouseButton.y));
                        if (mode == MODE_HOME) handleHomeClick(worldPos.x, worldPos.y);
                        else if (mode == MODE_BROWSE) handleClick(worldPos.x, worldPos.y);
                        else handleFormClick(worldPos.x, worldPos.y);
                    }
                } else if (event.type == sf::Event::TextEntered) {
                    if (mode == MODE_ADD_FORM || mode == MODE_RECORDS)
                        handleTyping(event.text.unicode);
                } else if (event.type == sf::Event::MouseWheelScrolled) {
                    if (mode == MODE_BROWSE) {
                        caseScroll -= (int)event.mouseWheelScroll.delta;
                        Case* active[MAX_CASES];
                        int total = engine->getActiveCases(active, SORT_BY_SEVERITY);
                        if (caseScroll > total - CASE_ROWS) caseScroll = total - CASE_ROWS;
                        if (caseScroll < 0) caseScroll = 0;
                    } else if (mode == MODE_RECORDS) {
                        recordsScroll -= (int)event.mouseWheelScroll.delta;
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

            if (mode == MODE_HOME) {
                drawHome();
            } else {
                window.clear(sf::Color(16, 20, 28));
                drawMap(tickFraction);
                drawPanels();
                for (int i = 0; i < BUTTON_COUNT; i++) buttons[i]->draw(window);
                drawBottom();
                if (mode != MODE_BROWSE) drawForm();
            }
            window.display();
        }
    }
};
