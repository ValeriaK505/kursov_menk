// Оценка качества программного средства по ГОСТ 28195-99 (WinAPI)
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <commctrl.h>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cmath>
#include "Model.h"
#ifdef _MSC_VER
#pragma comment(lib, "comctl32.lib")
#endif

// Таблица на экране (обертка над ListView)
class Table {
    HWND hwnd = nullptr;
    int rows = 0;
    int colorColumn = -1;                 // номер столбца отклонения
    std::vector<COLORREF> colors;         // цвет фона этого столбца по строкам
public:
    void create(HWND parent) {
        hwnd = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
            WS_CHILD | WS_VISIBLE | LVS_REPORT, 0, 0, 0, 0, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
        ListView_SetExtendedListViewStyle(hwnd, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
    }
    HWND handle() const { return hwnd; }

    void reset(const std::vector<std::pair<const wchar_t*, int>>& columns, int deviationColumn) {
        colorColumn = deviationColumn;
        colors.clear();
        ListView_DeleteAllItems(hwnd);
        while (ListView_DeleteColumn(hwnd, 0)) {}
        for (size_t i = 0; i < columns.size(); i++) {
            LVCOLUMNW c = {};
            c.mask = LVCF_TEXT | LVCF_WIDTH;
            c.pszText = const_cast<wchar_t*>(columns[i].first);
            c.cx = columns[i].second;
            SendMessageW(hwnd, LVM_INSERTCOLUMNW, i, (LPARAM)&c);
        }
        rows = 0;
    }

    void add(const std::vector<std::wstring>& cells, COLORREF color = CLR_DEFAULT) {
        colors.push_back(color);
        LVITEMW item = {};
        item.mask = LVIF_TEXT;
        item.iItem = rows;
        item.pszText = const_cast<wchar_t*>(cells[0].c_str());
        SendMessageW(hwnd, LVM_INSERTITEMW, 0, (LPARAM)&item);
        for (size_t i = 1; i < cells.size(); i++) {
            item.iSubItem = (int)i;
            item.pszText = const_cast<wchar_t*>(cells[i].c_str());
            SendMessageW(hwnd, LVM_SETITEMTEXTW, rows, (LPARAM)&item);
        }
        rows++;
    }

    // раскраска ячейки отклонения (сообщение NM_CUSTOMDRAW)
    LRESULT draw(NMLVCUSTOMDRAW* cd) const {
        switch (cd->nmcd.dwDrawStage) {
        case CDDS_PREPAINT:     return CDRF_NOTIFYITEMDRAW;
        case CDDS_ITEMPREPAINT: return CDRF_NOTIFYSUBITEMDRAW;
        case CDDS_ITEMPREPAINT | CDDS_SUBITEM: {
            size_t row = cd->nmcd.dwItemSpec;
            cd->clrTextBk = (cd->iSubItem == colorColumn && row < colors.size()) ? colors[row] : CLR_DEFAULT;
            return CDRF_NEWFONT;
        }
        }
        return CDRF_DODEFAULT;
    }
};

// Главное окно
class MainWindow {
    enum { ID_SUBCLASS = 1, ID_PHASE, ID_BUTTON };
    HWND hwnd = nullptr, label1, label2, cbSubclass, cbPhase, button, tabs;
    Table table;
    unsigned seed;
    QualityModel model;

    static std::wstring num(double x) {
        wchar_t s[32];
        swprintf(s, 32, L"%.3f", x);
        for (wchar_t* p = s; *p; p++) if (*p == L'.') *p = L',';
        return s;
    }
    // отклонение от эталона в процентах: (K - 1) * 100
    static double percent(const Indicator& x) { return (x.relative() - 1.0) * 100.0; }

    static std::wstring deviation(const Indicator& x) {
        double d = percent(x);
        wchar_t s[32];
        swprintf(s, 32, L"%+.1f%%", fabs(d) < 0.05 ? 0.0 : d);
        for (wchar_t* p = s; *p; p++) if (*p == L'.') *p = L',';
        return s;
    }

    // до 10% - зеленый, до 20% - оранжевый, больше 20% - красный; превышение эталона - зеленый
    static COLORREF color(const Indicator& x) {
        double lag = -percent(x);
        if (lag <= 10.0 + 1e-9) return RGB(146, 208, 80);
        if (lag <= 20.0 + 1e-9) return RGB(255, 180, 60);
        return RGB(255, 110, 110);
    }

    static const wchar_t* verdict(const Indicator& x) { return x.passed() ? L"соответствует" : L"ниже эталона"; }

    HWND control(const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id = 0) {
        HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h,
                                 hwnd, (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
        SendMessageW(c, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
        return c;
    }

    void createControls() {
        label1 = control(L"STATIC", L"Подкласс ПС:", 0, 10, 14, 90, 20);
        cbSubclass = control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 105, 10, 440, 320, ID_SUBCLASS);
        label2 = control(L"STATIC", L"Фаза ЖЦ:", 0, 560, 14, 65, 20);
        cbPhase = control(L"COMBOBOX", L"", CBS_DROPDOWNLIST, 630, 10, 220, 200, ID_PHASE);
        button = control(L"BUTTON", L"Новая оценка", BS_PUSHBUTTON, 865, 9, 140, 26, ID_BUTTON);

        const wchar_t* subclasses[] = {
            L"5011 - операционные системы", L"5012 - СУБД", L"5013 - инструментальные средства программирования",
            L"5014 - интерфейс и управление коммуникациями", L"5015 - организация вычислительного процесса",
            L"5016 - сервисные программы", L"5017 - обслуживание вычислительной техники",
            L"503 - прикладные программы для научных исследований", L"504 - прикладные программы для проектирования",
            L"505 - управление устройствами и техпроцессами", L"506 - решение экономических задач", L"509 - прочие ПС" };
        for (const wchar_t* s : subclasses) SendMessageW(cbSubclass, CB_ADDSTRING, 0, (LPARAM)s);
        const wchar_t* phases[] = { L"Анализ", L"Проектирование", L"Реализация", L"Тестирование", L"Изготовление", L"Сопровождение" };
        for (const wchar_t* s : phases) SendMessageW(cbPhase, CB_ADDSTRING, 0, (LPARAM)s);
        SendMessageW(cbSubclass, CB_SETCURSEL, 10, 0);
        SendMessageW(cbPhase, CB_SETCURSEL, 3, 0);

        tabs = control(WC_TABCONTROLW, L"", WS_CLIPSIBLINGS, 0, 0, 0, 0);
        const wchar_t* titles[] = { L"Оценочные элементы", L"Метрики", L"Критерии", L"Факторы", L"Итог" };
        for (int i = 0; i < 5; i++) {
            TCITEMW t = {};
            t.mask = TCIF_TEXT;
            t.pszText = const_cast<wchar_t*>(titles[i]);
            SendMessageW(tabs, TCM_INSERTITEMW, i, (LPARAM)&t);
        }
        table.create(hwnd);
        recalculate();
    }

    void recalculate() {
        model.build((int)SendMessageW(cbSubclass, CB_GETCURSEL, 0, 0), (int)SendMessageW(cbPhase, CB_GETCURSEL, 0, 0));
        show();
    }

    void show() {
        int page = TabCtrl_GetCurSel(tabs);
        SendMessageW(table.handle(), WM_SETREDRAW, FALSE, 0);
        if (page == 0) {
            table.reset({ {L"Код", 70}, {L"Наименование элемента", 430}, {L"Значение", 80}, {L"Эталон", 80}, {L"Отн. K", 80}, {L"Откл., %", 90}, {L"Вывод", 120} }, 5);
            for (auto& f : model.factors) for (auto& c : f.criteria) for (auto& m : c.metrics) for (auto& e : m.elements)
                table.add({ e.code, e.name, num(e.value), num(e.base), num(e.relative()), deviation(e), verdict(e) }, color(e));
        } else if (page == 1) {
            table.reset({ {L"Критерий", 70}, {L"Код", 50}, {L"Метрика", 310}, {L"Вес", 60}, {L"Абс. P", 80}, {L"Эталон", 80}, {L"Отн. K", 80}, {L"Откл., %", 90}, {L"Вывод", 120} }, 7);
            for (auto& f : model.factors) for (auto& c : f.criteria) for (auto& m : c.metrics)
                table.add({ c.code, m.code, m.name, num(m.weight), num(m.value), num(m.base), num(m.relative()), deviation(m), verdict(m) }, color(m));
        } else if (page == 2) {
            table.reset({ {L"Номер", 60}, {L"Критерий", 320}, {L"Вес", 60}, {L"Абс. P", 90}, {L"Эталон", 90}, {L"Отн. K", 90}, {L"Откл., %", 90}, {L"Вывод", 130} }, 6);
            for (auto& f : model.factors) for (auto& c : f.criteria)
                table.add({ c.code, c.name, num(c.weight), num(c.value), num(c.base), num(c.relative()), deviation(c), verdict(c) }, color(c));
        } else if (page == 3) {
            table.reset({ {L"Номер", 60}, {L"Фактор", 320}, {L"Абс. P", 100}, {L"Эталон", 100}, {L"Отн. K", 100}, {L"Откл., %", 90}, {L"Вывод", 140} }, 5);
            for (auto& f : model.factors)
                table.add({ f.code, f.name, num(f.value), num(f.base), num(f.relative()), deviation(f), verdict(f) }, color(f));
        } else {
            table.reset({ {L"Показатель", 460}, {L"Значение", 200}, {L"Откл., %", 100} }, 2);
            int all = 0, ok = 0;
            for (auto& f : model.factors) for (auto& c : f.criteria) { all++; if (c.passed()) ok++; }
            for (auto& f : model.factors) table.add({ L"Фактор «" + f.name + L"», отн. K", num(f.relative()), deviation(f) }, color(f));
            table.add({ L"Оцененных критериев", std::to_wstring(all) });
            table.add({ L"Критериев не ниже эталона", std::to_wstring(ok) });
            table.add({ L"Средний относительный показатель (справочно)", num(model.total()) });
            table.add({ L"Заключение", ok == all ? L"соответствует эталону" : L"требуется доработка" });
            table.add({ L"Номер набора случайных данных", std::to_wstring(seed) });
        }
        SendMessageW(table.handle(), WM_SETREDRAW, TRUE, 0);
        InvalidateRect(table.handle(), nullptr, TRUE);
    }

    void resize(int w, int h) {
        MoveWindow(tabs, 10, 45, w - 20, 26, TRUE);
        MoveWindow(table.handle(), 10, 72, w - 20, h - 82, TRUE);
    }

    LRESULT message(UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
        case WM_CREATE: createControls(); return 0;
        case WM_SIZE:   resize(LOWORD(lp), HIWORD(lp)); return 0;
        case WM_COMMAND:
            if (LOWORD(wp) == ID_BUTTON) { model.generate(++seed); recalculate(); }
            else if (HIWORD(wp) == CBN_SELCHANGE) recalculate();
            return 0;
        case WM_NOTIFY:
            if (((NMHDR*)lp)->hwndFrom == table.handle() && ((NMHDR*)lp)->code == NM_CUSTOMDRAW)
                return table.draw((NMLVCUSTOMDRAW*)lp);
            if (((NMHDR*)lp)->hwndFrom == tabs && ((NMHDR*)lp)->code == TCN_SELCHANGE) show();
            return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_NCCREATE) {
            MainWindow* self = (MainWindow*)((CREATESTRUCTW*)lp)->lpCreateParams;
            self->hwnd = h;
            SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)self);
        }
        MainWindow* self = (MainWindow*)GetWindowLongPtrW(h, GWLP_USERDATA);
        return self ? self->message(msg, wp, lp) : DefWindowProcW(h, msg, wp, lp);
    }

public:
    explicit MainWindow(unsigned s) : seed(s), model(s) {}

    int run(HINSTANCE instance, int showCmd) {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = proc;
        wc.hInstance = instance;
        wc.lpszClassName = L"QualityWindow";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        RegisterClassW(&wc);
        CreateWindowExW(0, wc.lpszClassName, L"Оценка качества ПС по ГОСТ 28195-99", WS_OVERLAPPEDWINDOW,
                        CW_USEDEFAULT, CW_USEDEFAULT, 1040, 640, nullptr, nullptr, instance, this);
        ShowWindow(hwnd, showCmd);
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return 0;
    }
};

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR cmd, int showCmd) {
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_TAB_CLASSES };
    InitCommonControlsEx(&icc);
    unsigned seed = atoi(cmd);                       // необязательный номер набора данных
    if (seed == 0) seed = (unsigned)time(nullptr) % 100000;
    MainWindow window(seed);
    return window.run(instance, showCmd);
}
