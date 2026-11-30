
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>

#define MAX_CENTERS 5000
#define MAX_ROADS 10000
#define LOG_SIZE 30000

#define ID_NEAREST 1
#define ID_SORT 2
#define ID_SEARCH 3
#define ID_ROUTE 4
#define ID_READINESS 5
#define ID_CLEAR 6

#define NAVY RGB(12,29,55)
#define BLUE RGB(48,125,190)
#define BG RGB(239,245,252)
#define WHITE RGB(255,255,255)
#define TEXT RGB(31,50,73)
#define MUTED RGB(111,133,157)
#define BORDER RGB(215,228,241)
#define GREEN RGB(38,150,112)

typedef struct {
    char id[32], name[128], locality[64], category[32], contact[64];
    int capacity, stock;
    double latitude, longitude;
} Center;

typedef struct {
    char origin[64], destination[64], condition[32];
    double distance, risk;
    int vehicleCapacity;
} Road;

static Center centers[MAX_CENTERS];
static Road roads[MAX_ROADS];

static int centerCount = 0;
static int roadCount = 0;

static HWND mainWindow;
static HWND localityBox;
static HWND categoryBox;
static HWND searchBox;
static HWND outputBox;

static HFONT normalFont;
static HFONT titleFont;
static HFONT headingFont;
static HFONT smallFont;

static char logText[LOG_SIZE];

static const char *localities[] = {
    "Prem Nagar", "Bidholi", "Kandoli", "Suddhowala",
    "Clement Town", "Ballupur", "ISBT", "Rajpur Road",
    "Dalanwala", "Clock Tower", "Mussoorie Diversion",
    "Raipur", "Sahastradhara", "Doiwala",
    "Vikas Nagar", "Rishikesh"
};

static const char *categories[] = {
    "All", "Hospital", "Shelter", "Food", "Supply"
};

/* =====================================================
   DATA HANDLING
   ===================================================== */

static void log_message(const char *format, ...)
{
    char line[2048];
    va_list args;

    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);

    if (strlen(logText) + strlen(line) + 3 >= LOG_SIZE)
        logText[0] = '\0';

    strcat(logText, line);
    strcat(logText, "\r\n");

    if (outputBox) {
        SetWindowTextA(outputBox, logText);
        SendMessageA(outputBox, EM_SETSEL, (WPARAM)-1, (LPARAM)-1);
        SendMessageA(outputBox, EM_SCROLLCARET, 0, 0);
    }
}

static void trim(char *text)
{
    char *start = text;
    char *end;

    while (*start == ' ' || *start == '\t' ||
           *start == '\r' || *start == '\n')
        start++;

    end = start + strlen(start);

    while (end > start &&
           (end[-1] == ' ' || end[-1] == '\t' ||
            end[-1] == '\r' || end[-1] == '\n'))
        end--;

    *end = '\0';

    if (start != text)
        memmove(text, start, strlen(start) + 1);
}

static int split_csv(char *line, char *fields[], int maxFields)
{
    int count = 0;
    int quoted = 0;
    char *start = line;
    char *p = line;

    while (*p && count < maxFields) {
        if (*p == '"')
            quoted = !quoted;
        else if (*p == ',' && !quoted) {
            *p = '\0';
            fields[count++] = start;
            start = p + 1;
        }
        p++;
    }

    if (count < maxFields)
        fields[count++] = start;

    for (int i = 0; i < count; i++) {
        trim(fields[i]);

        if (fields[i][0] == '"' &&
            fields[i][strlen(fields[i]) - 1] == '"') {
            fields[i][strlen(fields[i]) - 1] = '\0';
            memmove(fields[i], fields[i] + 1, strlen(fields[i]));
        }
    }

    return count;
}

static int load_centers_csv(const char *filename)
{
    FILE *file = fopen(filename, "r");
    char line[2048];
    int loaded = 0;

    if (!file) {
        log_message("ERROR: Could not open %s", filename);
        return 0;
    }

    fgets(line, sizeof(line), file);

    while (fgets(line, sizeof(line), file) &&
           centerCount < MAX_CENTERS) {

        char *fields[12];
        int count;

        if (strlen(line) < 5)
            continue;

        count = split_csv(line, fields, 12);

        if (count < 9)
            continue;

        strncpy(centers[centerCount].id, fields[0], 31);
        strncpy(centers[centerCount].name, fields[1], 127);
        strncpy(centers[centerCount].locality, fields[2], 63);
        strncpy(centers[centerCount].category, fields[3], 31);

        centers[centerCount].capacity = atoi(fields[4]);
        centers[centerCount].stock = atoi(fields[5]);
        centers[centerCount].latitude = atof(fields[6]);
        centers[centerCount].longitude = atof(fields[7]);

        strncpy(centers[centerCount].contact, fields[8], 63);

        centerCount++;
        loaded++;
    }

    fclose(file);

    log_message("Loaded %d relief-center records from %s.",
                loaded, filename);

    return loaded;
}

static int load_roads_csv(const char *filename)
{
    FILE *file = fopen(filename, "r");
    char line[2048];
    int loaded = 0;

    if (!file) {
        log_message("ERROR: Could not open %s", filename);
        return 0;
    }

    fgets(line, sizeof(line), file);

    while (fgets(line, sizeof(line), file) &&
           roadCount < MAX_ROADS) {

        char *fields[10];
        int count;

        if (strlen(line) < 5)
            continue;

        count = split_csv(line, fields, 10);

        if (count < 6)
            continue;

        strncpy(roads[roadCount].origin, fields[0], 63);
        strncpy(roads[roadCount].destination, fields[1], 63);

        roads[roadCount].distance = atof(fields[2]);

        strncpy(roads[roadCount].condition, fields[3], 31);

        roads[roadCount].risk = atof(fields[4]);
        roads[roadCount].vehicleCapacity = atoi(fields[5]);

        roadCount++;
        loaded++;
    }

    fclose(file);

    log_message("Loaded %d road-network records from %s.",
                loaded, filename);

    return loaded;
}

/* =====================================================
   ALGORITHMS AND OPERATIONS
   ===================================================== */

static double distance_km(
    double lat1, double lon1,
    double lat2, double lon2)
{
    double x = (lat1 - lat2) * 111.0;
    double y = (lon1 - lon2) * 96.0;

    return sqrt(x * x + y * y);
}

static int find_nearest_center(
    const char *locality,
    const char *category)
{
    int best = -1;
    double bestDistance = 999999.0;

    for (int i = 0; i < centerCount; i++) {
        double distance;

        if (strcmp(category, "All") != 0 &&
            strcmp(centers[i].category, category) != 0)
            continue;

        distance = distance_km(
            centers[i].latitude,
            centers[i].longitude,
            30.3250,
            78.0430);

        if (strcmp(centers[i].locality, locality) == 0)
            distance *= 0.25;

        if (distance < bestDistance) {
            bestDistance = distance;
            best = i;
        }
    }

    return best;
}

static void nearest_center_action(void)
{
    int localityIndex = (int)SendMessageA(
        localityBox, CB_GETCURSEL, 0, 0);

    int categoryIndex = (int)SendMessageA(
        categoryBox, CB_GETCURSEL, 0, 0);

    if (localityIndex < 0 || categoryIndex < 0) {
        log_message("Select a locality and service category.");
        return;
    }

    int result = find_nearest_center(
        localities[localityIndex],
        categories[categoryIndex]);

    if (result < 0) {
        log_message("No matching center found for %s.",
                    localities[localityIndex]);
        return;
    }

    log_message("NEAREST RELIEF CENTER");
    log_message("Locality: %s", localities[localityIndex]);
    log_message("Center: %s", centers[result].name);
    log_message("Category: %s", centers[result].category);

    log_message("Distance: %.2f km",
        distance_km(
            centers[result].latitude,
            centers[result].longitude,
            30.3250,
            78.0430));

    log_message("Stock: %d / %d",
        centers[result].stock,
        centers[result].capacity);

    log_message("Contact: %s", centers[result].contact);
}

static int compare_stock(const void *a, const void *b)
{
    const Center *left = (const Center *)a;
    const Center *right = (const Center *)b;

    return right->stock - left->stock;
}

static void sort_centers_action(void)
{
    if (centerCount == 0) {
        log_message("No center records are loaded.");
        return;
    }

    qsort(centers, centerCount, sizeof(Center), compare_stock);

    log_message("CENTERS SORTED BY AVAILABLE STOCK");

    for (int i = 0; i < centerCount && i < 10; i++) {
        log_message("%d. %s | %s | %d units available",
            i + 1,
            centers[i].name,
            centers[i].locality,
            centers[i].stock);
    }
}

static void directory_search_action(void)
{
    char query[128];
    int matches = 0;

    GetWindowTextA(searchBox, query, sizeof(query));
    trim(query);

    if (strlen(query) == 0) {
        log_message("Enter a center name, locality or category.");
        return;
    }

    log_message("DIRECTORY SEARCH RESULTS");

    for (int i = 0; i < centerCount; i++) {
        if (strstr(centers[i].name, query) ||
            strstr(centers[i].locality, query) ||
            strstr(centers[i].category, query) ||
            strstr(centers[i].id, query)) {

            log_message("Match: %s | %s | %s | %s",
                centers[i].id,
                centers[i].name,
                centers[i].category,
                centers[i].contact);

            matches++;
        }
    }

    log_message("Search completed: %d match(es).", matches);
}

static void route_review_action(void)
{
    int open = 0;
    int damaged = 0;
    int blocked = 0;
    double totalDistance = 0.0;

    for (int i = 0; i < roadCount; i++) {
        totalDistance += roads[i].distance;

        if (strcmp(roads[i].condition, "Open") == 0)
            open++;
        else if (strcmp(roads[i].condition, "Damaged") == 0)
            damaged++;
        else if (strcmp(roads[i].condition, "Blocked") == 0)
            blocked++;
    }

    log_message("ROAD SAFETY REVIEW");
    log_message("Open: %d | Damaged: %d | Blocked: %d",
                open, damaged, blocked);

    log_message("Total monitored road distance: %.2f km.",
                totalDistance);

    for (int i = 0; i < roadCount && i < 8; i++) {
        double adjusted =
            roads[i].distance * (1.0 + roads[i].risk);

        log_message("%s -> %s | %.2f km adjusted distance | %s",
            roads[i].origin,
            roads[i].destination,
            adjusted,
            roads[i].condition);
    }
}

static void readiness_report_action(void)
{
    int totalCapacity = 0;
    int totalStock = 0;
    int hospitals = 0;
    int shelters = 0;
    int foodHubs = 0;
    int supplyDepots = 0;

    for (int i = 0; i < centerCount; i++) {
        totalCapacity += centers[i].capacity;
        totalStock += centers[i].stock;

        if (strcmp(centers[i].category, "Hospital") == 0)
            hospitals++;
        else if (strcmp(centers[i].category, "Shelter") == 0)
            shelters++;
        else if (strcmp(centers[i].category, "Food") == 0)
            foodHubs++;
        else if (strcmp(centers[i].category, "Supply") == 0)
            supplyDepots++;
    }

    log_message("EMERGENCY READINESS REPORT");

    log_message("Loaded records: %d centers, %d road segments.",
                centerCount, roadCount);

    log_message("Hospitals: %d | Shelters: %d | Food hubs: %d | Supply depots: %d",
                hospitals, shelters, foodHubs, supplyDepots);

    log_message("Total capacity: %d units.", totalCapacity);
    log_message("Current stock: %d units.", totalStock);

    if (totalCapacity > 0) {
        log_message("Overall stock availability: %.1f%%.",
            ((double)totalStock / totalCapacity) * 100.0);
    }
}

/* =====================================================
   DRAWING HELPERS
   ===================================================== */

static void draw_panel(
    HDC dc, int x1, int y1, int x2, int y2,
    COLORREF color)
{
    HBRUSH brush = CreateSolidBrush(color);
    HPEN pen = CreatePen(PS_SOLID, 1, BORDER);

    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);

    RoundRect(dc, x1, y1, x2, y2, 12, 12);

    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);

    DeleteObject(brush);
    DeleteObject(pen);
}

static void draw_text(
    HDC dc, const char *text,
    int x, int y, HFONT font, COLORREF color)
{
    HGDIOBJ oldFont = SelectObject(dc, font);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);

    TextOutA(dc, x, y, text, (int)strlen(text));

    SelectObject(dc, oldFont);
}

static void create_button(
    HWND parent, const char *text,
    int x, int y, int width, int height, int id)
{
    HWND button = CreateWindowA(
        "BUTTON",
        text,
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
        x, y, width, height,
        parent,
        (HMENU)(INT_PTR)id,
        GetModuleHandle(NULL),
        NULL);

    SendMessageA(button, WM_SETFONT,
                 (WPARAM)normalFont, TRUE);
}

static void paint_background(HDC dc, RECT *rect)
{
    HBRUSH brush = CreateSolidBrush(BG);
    FillRect(dc, rect, brush);
    DeleteObject(brush);
}

/* =====================================================
   CONTROL LAYOUT
   ===================================================== */

static void layout_controls(HWND window)
{
    MoveWindow(localityBox, 305, 290, 390, 240, TRUE);
    MoveWindow(categoryBox, 735, 290, 390, 240, TRUE);

    MoveWindow(searchBox, 305, 421, 575, 34, TRUE);

    MoveWindow(
        GetDlgItem(window, ID_SEARCH),
        900, 419, 225, 40, TRUE);

    MoveWindow(outputBox, 295, 548, 830, 120, TRUE);
}

/* =====================================================
   WINDOW PROCEDURE
   ===================================================== */

static LRESULT CALLBACK window_proc(
    HWND window, UINT message,
    WPARAM wParam, LPARAM lParam)
{
    switch (message) {

    case WM_CREATE:
    {
        normalFont = CreateFontA(
            16, 0, 0, 0, FW_NORMAL,
            FALSE, FALSE, FALSE,
            ANSI_CHARSET, OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE,
            "Segoe UI");

        titleFont = CreateFontA(
            27, 0, 0, 0, FW_BOLD,
            FALSE, FALSE, FALSE,
            ANSI_CHARSET, OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE,
            "Segoe UI");

        headingFont = CreateFontA(
            18, 0, 0, 0, FW_SEMIBOLD,
            FALSE, FALSE, FALSE,
            ANSI_CHARSET, OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE,
            "Segoe UI");

        smallFont = CreateFontA(
            13, 0, 0, 0, FW_NORMAL,
            FALSE, FALSE, FALSE,
            ANSI_CHARSET, OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE,
            "Segoe UI");

        /* SIDEBAR NAVIGATION */

        create_button(window, "Find Nearest Center",
                      20, 180, 195, 43, ID_NEAREST);

        create_button(window, "Sort by Stock",
                      20, 235, 195, 43, ID_SORT);

        create_button(window, "Route Review",
                      20, 290, 195, 43, ID_ROUTE);

        create_button(window, "Readiness Report",
                      20, 345, 195, 43, ID_READINESS);

        create_button(window, "Clear Results",
                      20, 400, 195, 43, ID_CLEAR);

        /* LOCALITY DROPDOWN */

        localityBox = CreateWindowA(
            "COMBOBOX", "",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL |
            CBS_DROPDOWNLIST | WS_TABSTOP,
            305, 290, 390, 260,
            window, (HMENU)101,
            GetModuleHandle(NULL), NULL);

        /* CATEGORY DROPDOWN */

        categoryBox = CreateWindowA(
            "COMBOBOX", "",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL |
            CBS_DROPDOWNLIST | WS_TABSTOP,
            735, 290, 390, 260,
            window, (HMENU)102,
            GetModuleHandle(NULL), NULL);

        /* SEARCH INPUT */

        searchBox = CreateWindowA(
            "EDIT", "",
            WS_CHILD | WS_VISIBLE | WS_BORDER |
            ES_AUTOHSCROLL | WS_TABSTOP,
            305, 421, 575, 34,
            window, (HMENU)103,
            GetModuleHandle(NULL), NULL);

        /* SEARCH BUTTON */

        create_button(window, "Search Directory",
                      900, 419, 225, 40, ID_SEARCH);

        /* OUTPUT CONSOLE */

        outputBox = CreateWindowA(
            "EDIT", "",
            WS_CHILD | WS_VISIBLE | WS_BORDER |
            ES_MULTILINE | ES_AUTOVSCROLL |
            ES_READONLY | WS_VSCROLL,
            295, 548, 830, 120,
            window, (HMENU)104,
            GetModuleHandle(NULL), NULL);

        SendMessageA(localityBox, WM_SETFONT,
                     (WPARAM)normalFont, TRUE);

        SendMessageA(categoryBox, WM_SETFONT,
                     (WPARAM)normalFont, TRUE);

        SendMessageA(searchBox, WM_SETFONT,
                     (WPARAM)normalFont, TRUE);

        SendMessageA(outputBox, WM_SETFONT,
                     (WPARAM)normalFont, TRUE);

        /* POPULATE LOCALITIES */

        for (int i = 0;
             i < (int)(sizeof(localities) / sizeof(localities[0]));
             i++) {
            SendMessageA(localityBox, CB_ADDSTRING,
                         0, (LPARAM)localities[i]);
        }

        /* POPULATE CATEGORIES */

        for (int i = 0;
             i < (int)(sizeof(categories) / sizeof(categories[0]));
             i++) {
            SendMessageA(categoryBox, CB_ADDSTRING,
                         0, (LPARAM)categories[i]);
        }

        SendMessageA(localityBox, CB_SETCURSEL, 0, 0);
        SendMessageA(categoryBox, CB_SETCURSEL, 0, 0);

        /* LOAD ALL ORIGINAL DATASETS */

        load_centers_csv("dehradun_relief_centers.csv");
        load_roads_csv("dehradun_road_network.csv");

        load_centers_csv("dehradun_relief_centers_expanded.csv");
        load_roads_csv("dehradun_road_network_expanded.csv");

        log_message("SYSTEM INITIALIZED");
        log_message("Emergency relief control system is ready.");
        log_message("Select an operation from the navigation panel.");

        break;
    }

    case WM_SIZE:
        layout_controls(window);
        InvalidateRect(window, NULL, TRUE);
        break;

    /* BUTTON OPERATIONS */

    case WM_COMMAND:

        if (HIWORD(wParam) == BN_CLICKED) {
            switch (LOWORD(wParam)) {

            case ID_NEAREST:
                nearest_center_action();
                break;

            case ID_SORT:
                sort_centers_action();
                break;

            case ID_SEARCH:
                directory_search_action();
                break;

            case ID_ROUTE:
                route_review_action();
                break;

            case ID_READINESS:
                readiness_report_action();
                break;

            case ID_CLEAR:
                logText[0] = '\0';
                SetWindowTextA(outputBox, "");
                break;
            }
        }

        break;

    /* CUSTOM BUTTON DESIGN */

    case WM_DRAWITEM:
    {
        DRAWITEMSTRUCT *item = (DRAWITEMSTRUCT *)lParam;

        if (item->CtlType == ODT_BUTTON) {

            RECT r = item->rcItem;

            COLORREF buttonColor = RGB(34, 75, 116);

            if (item->CtlID == ID_NEAREST ||
                item->CtlID == ID_SEARCH)
                buttonColor = RGB(45, 125, 193);

            if (item->CtlID == ID_CLEAR)
                buttonColor = RGB(65, 85, 108);

            if (item->itemState & ODS_SELECTED)
                buttonColor = RGB(25, 94, 151);

            HBRUSH brush = CreateSolidBrush(buttonColor);
            HPEN pen = CreatePen(PS_SOLID, 1, buttonColor);

            HGDIOBJ oldBrush = SelectObject(item->hDC, brush);
            HGDIOBJ oldPen = SelectObject(item->hDC, pen);

            RoundRect(item->hDC,
                r.left, r.top, r.right, r.bottom, 9, 9);

            SelectObject(item->hDC, oldBrush);
            SelectObject(item->hDC, oldPen);

            DeleteObject(brush);
            DeleteObject(pen);

            char text[128];

            GetWindowTextA(item->hwndItem, text, sizeof(text));

            SetBkMode(item->hDC, TRANSPARENT);
            SetTextColor(item->hDC, WHITE);

            SelectObject(item->hDC, normalFont);

            DrawTextA(item->hDC, text, -1, &r,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            return TRUE;
        }

        break;
    }

    /* INPUT AND OUTPUT COLOURS */

    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    {
        HDC dc = (HDC)wParam;

        static HBRUSH inputBrush = NULL;
        static HBRUSH outputBrush = NULL;

        if (!inputBrush)
            inputBrush = CreateSolidBrush(WHITE);

        if (!outputBrush)
            outputBrush = CreateSolidBrush(RGB(247, 250, 254));

        if ((HWND)lParam == outputBox) {
            SetTextColor(dc, TEXT);
            SetBkColor(dc, RGB(247, 250, 254));
            return (LRESULT)outputBrush;
        }

        SetTextColor(dc, TEXT);
        SetBkColor(dc, WHITE);

        return (LRESULT)inputBrush;
    }

    /* DASHBOARD DESIGN */

    case WM_PAINT:
    {
        PAINTSTRUCT paint;
        RECT rect;

        HDC dc = BeginPaint(window, &paint);

        GetClientRect(window, &rect);
        paint_background(dc, &rect);

        /* SIDEBAR */

        {
            RECT sidebar = {0, 0, 240, rect.bottom};
            HBRUSH brush = CreateSolidBrush(NAVY);

            FillRect(dc, &sidebar, brush);
            DeleteObject(brush);
        }

        draw_text(dc, "RELIEF",
                  25, 30, titleFont, WHITE);

        draw_text(dc, "CONTROL CENTER",
                  27, 73, smallFont, RGB(143,190,230));

        draw_text(dc, "MAIN NAVIGATION",
                  25, 145, smallFont, RGB(137,171,204));

        draw_text(dc, "DEHRADUN",
                  25, rect.bottom - 55, headingFont, WHITE);

        draw_text(dc, "Emergency management",
                  25, rect.bottom - 29, smallFont,
                  RGB(143,190,230));

        /* HEADER */

        draw_text(dc, "Emergency Relief Dashboard",
                  275, 25, titleFont, NAVY);

        draw_text(dc,
                  "Manage relief centers, resources and road conditions.",
                  278, 65, normalFont, MUTED);

        /* SYSTEM STATUS */

        draw_panel(dc, 980, 27, 1150, 70,
                   RGB(226,246,238));

        {
            HBRUSH greenBrush = CreateSolidBrush(GREEN);
            HGDIOBJ old = SelectObject(dc, greenBrush);

            Ellipse(dc, 995, 43, 1007, 55);

            SelectObject(dc, old);
            DeleteObject(greenBrush);
        }

        draw_text(dc, "SYSTEM READY",
                  1015, 40, smallFont, RGB(36,117,87));

        /* STATISTICS CARDS */

        draw_panel(dc, 275, 95, 565, 180, WHITE);
        draw_panel(dc, 585, 95, 875, 180, WHITE);
        draw_panel(dc, 895, 95, 1150, 180, WHITE);

        draw_text(dc, "RELIEF CENTERS",
                  295, 110, smallFont, MUTED);

        char centerText[40];
        sprintf(centerText, "%d", centerCount);

        draw_text(dc, centerText,
                  295, 130, titleFont, NAVY);

        draw_text(dc, "Records loaded",
                  295, 161, smallFont, MUTED);

        draw_text(dc, "ROAD SEGMENTS",
                  605, 110, smallFont, MUTED);

        char roadText[40];
        sprintf(roadText, "%d", roadCount);

        draw_text(dc, roadText,
                  605, 130, titleFont, NAVY);

        draw_text(dc, "Network records loaded",
                  605, 161, smallFont, MUTED);

        draw_text(dc, "LOCALITIES",
                  915, 110, smallFont, MUTED);

        draw_text(dc, "16",
                  915, 130, titleFont, NAVY);

        draw_text(dc, "Service areas available",
                  915, 161, smallFont, MUTED);

        /* RESOURCE LOCATOR PANEL */

        draw_panel(dc, 275, 195, 1150, 350, WHITE);

        draw_text(dc, "Resource Locator",
                  300, 210, headingFont, NAVY);

        draw_text(dc,
                  "Select your requirements to find the nearest relief center.",
                  300, 240, smallFont, MUTED);

        /* LABELS ARE ABOVE DROPDOWNS */

        draw_text(dc, "SELECT LOCALITY",
                  305, 265, smallFont, MUTED);

        draw_text(dc, "SERVICE CATEGORY",
                  735, 265, smallFont, MUTED);

        /* DIRECTORY SEARCH PANEL */

        draw_panel(dc, 275, 365, 1150, 465, WHITE);

        draw_text(dc, "Directory Search",
                  300, 378, headingFont, NAVY);

        draw_text(dc,
                  "Search for a relief center, locality or service type.",
                  300, 402, smallFont, MUTED);

        /* RESULTS PANEL */

        draw_panel(dc, 275, 480, 1150, 685, WHITE);

        draw_text(dc, "System Output",
                  300, 492, headingFont, NAVY);

        draw_text(dc,
                  "Operation results, resource details and system messages.",
                  300, 520, smallFont, MUTED);

        EndPaint(window, &paint);

        break;
    }

    case WM_DESTROY:

        DeleteObject(normalFont);
        DeleteObject(titleFont);
        DeleteObject(headingFont);
        DeleteObject(smallFont);

        PostQuitMessage(0);
        break;

    default:

        return DefWindowProcA(
            window, message, wParam, lParam);
    }

    return 0;
}

/* =====================================================
   APPLICATION ENTRY POINT
   ===================================================== */

int WINAPI WinMain(
    HINSTANCE instance,
    HINSTANCE previous,
    LPSTR commandLine,
    int showCommand)
{
    WNDCLASSA windowClass;
    MSG message;

    (void)previous;
    (void)commandLine;
    (void)showCommand;

    memset(&windowClass, 0, sizeof(windowClass));

    windowClass.lpfnWndProc = window_proc;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = "ReliefControlWindow";
    windowClass.hCursor = LoadCursor(NULL, IDC_ARROW);
    windowClass.hbrBackground = CreateSolidBrush(BG);

    RegisterClassA(&windowClass);

    mainWindow = CreateWindowA(
        "ReliefControlWindow",
        "Dehradun Emergency Relief Control",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        50, 30, 1260, 740,
        NULL, NULL,
        instance, NULL);

    if (!mainWindow) {
        MessageBoxA(
            NULL,
            "Unable to create the application window.",
            "Startup Error",
            MB_ICONERROR);

        return 1;
    }

    while (GetMessageA(&message, NULL, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }

    return 0;
}
