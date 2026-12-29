#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

#define BARRA 44          // alto de la barra de colores de arriba
#define CANT_COLORES 12
#define TAM_CUADRO 26
#define MAX_PASOS 10      // cuantas veces se puede deshacer

COLORREF colores[CANT_COLORES] = {
    RGB(0, 0, 0),       RGB(255, 255, 255), RGB(128, 128, 128), RGB(220, 30, 30),
    RGB(255, 140, 0),   RGB(250, 220, 0),   RGB(40, 170, 60),   RGB(0, 160, 200),
    RGB(30, 60, 220),   RGB(130, 50, 200),  RGB(240, 100, 180), RGB(120, 70, 30)
};

int color_actual = 0;
int grosor = 5;

// el dibujo se guarda en un bitmap en memoria asi no se borra al minimizar
HDC lienzo = NULL;
HBITMAP lienzo_bmp = NULL;
int lienzo_w, lienzo_h;

// copias del lienzo para deshacer, la ultima es la mas nueva
HBITMAP pasos[MAX_PASOS];
int cant_pasos = 0;

int dibujando = 0;   // 1 = pincel, 2 = goma
POINT ultimo;

void limpiar_lienzo(void) {
    RECT rc = {0, 0, lienzo_w, lienzo_h};
    FillRect(lienzo, &rc, (HBRUSH)GetStockObject(WHITE_BRUSH));
}

void crear_lienzo(HWND hwnd) {
    HDC hdc = GetDC(hwnd);
    lienzo_w = GetSystemMetrics(SM_CXSCREEN);
    lienzo_h = GetSystemMetrics(SM_CYSCREEN);
    lienzo = CreateCompatibleDC(hdc);
    lienzo_bmp = CreateCompatibleBitmap(hdc, lienzo_w, lienzo_h);
    SelectObject(lienzo, lienzo_bmp);
    limpiar_lienzo();
    ReleaseDC(hwnd, hdc);
}

// se llama antes de cada cambio
void guardar_paso(void) {
    HBITMAP copia = CreateCompatibleBitmap(lienzo, lienzo_w, lienzo_h);
    if (!copia) return;

    HDC tmp = CreateCompatibleDC(lienzo);
    HBITMAP viejo = SelectObject(tmp, copia);
    BitBlt(tmp, 0, 0, lienzo_w, lienzo_h, lienzo, 0, 0, SRCCOPY);
    SelectObject(tmp, viejo);
    DeleteDC(tmp);

    // si esta lleno se pierde el mas viejo
    if (cant_pasos == MAX_PASOS) {
        DeleteObject(pasos[0]);
        for (int i = 1; i < MAX_PASOS; i++)
            pasos[i - 1] = pasos[i];
        cant_pasos--;
    }
    pasos[cant_pasos++] = copia;
}

void deshacer(void) {
    if (cant_pasos == 0) return;
    HBITMAP anterior = pasos[--cant_pasos];
    SelectObject(lienzo, anterior);
    DeleteObject(lienzo_bmp);
    lienzo_bmp = anterior;
}

void trazar_linea(POINT a, POINT b, COLORREF color) {
    HPEN pen = CreatePen(PS_SOLID, grosor, color);
    HPEN viejo = SelectObject(lienzo, pen);
    MoveToEx(lienzo, a.x, a.y, NULL);
    LineTo(lienzo, b.x, b.y);
    SelectObject(lienzo, viejo);
    DeleteObject(pen);
}

void dibujar_barra(HDC hdc, int ancho) {
    RECT rc = {0, 0, ancho, BARRA};
    HBRUSH fondo = CreateSolidBrush(RGB(230, 230, 235));
    FillRect(hdc, &rc, fondo);
    DeleteObject(fondo);

    for (int i = 0; i < CANT_COLORES; i++) {
        int x = 10 + i * (TAM_CUADRO + 6);
        int y = (BARRA - TAM_CUADRO) / 2;

        // marco mas grueso en el color elegido
        HPEN pen = CreatePen(PS_SOLID, i == color_actual ? 3 : 1,
                             i == color_actual ? RGB(0, 120, 255) : RGB(100, 100, 100));
        HBRUSH br = CreateSolidBrush(colores[i]);
        HPEN vp = SelectObject(hdc, pen);
        HBRUSH vb = SelectObject(hdc, br);
        Rectangle(hdc, x, y, x + TAM_CUADRO, y + TAM_CUADRO);
        SelectObject(hdc, vp);
        SelectObject(hdc, vb);
        DeleteObject(pen);
        DeleteObject(br);
    }

    char texto[160];
    sprintf(texto, "Grosor: %d  (ruedita o +/-)   Click der: goma   C: borrar   S: guardar   Ctrl+Z: deshacer", grosor);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(40, 40, 40));
    TextOut(hdc, 20 + CANT_COLORES * (TAM_CUADRO + 6), 14, texto, (int)strlen(texto));
}

int click_en_paleta(int x, int y) {
    int top = (BARRA - TAM_CUADRO) / 2;
    if (y < top || y > top + TAM_CUADRO) return -1;
    for (int i = 0; i < CANT_COLORES; i++) {
        int cx = 10 + i * (TAM_CUADRO + 6);
        if (x >= cx && x <= cx + TAM_CUADRO) return i;
    }
    return -1;
}

// guarda la parte visible del dibujo como un .bmp de 24 bits
int guardar_bmp(const char *nombre, int w, int h) {
    h -= BARRA;
    if (w <= 0 || h <= 0) return 0;

    HDC tmp = CreateCompatibleDC(lienzo);
    HBITMAP bmp = CreateCompatibleBitmap(lienzo, w, h);
    HBITMAP viejo = SelectObject(tmp, bmp);
    BitBlt(tmp, 0, 0, w, h, lienzo, 0, BARRA, SRCCOPY);
    SelectObject(tmp, viejo);

    int fila = (w * 3 + 3) & ~3;   // cada fila tiene que ser multiplo de 4 bytes
    int tam = fila * h;

    BITMAPINFOHEADER info = {0};
    info.biSize = sizeof(info);
    info.biWidth = w;
    info.biHeight = h;
    info.biPlanes = 1;
    info.biBitCount = 24;
    info.biCompression = BI_RGB;
    info.biSizeImage = tam;

    unsigned char *pixeles = malloc(tam);
    int ok = 0;
    if (pixeles && GetDIBits(tmp, bmp, 0, h, pixeles, (BITMAPINFO *)&info, DIB_RGB_COLORS)) {
        BITMAPFILEHEADER cab = {0};
        cab.bfType = 0x4D42;  // "BM"
        cab.bfOffBits = sizeof(cab) + sizeof(info);
        cab.bfSize = cab.bfOffBits + tam;

        FILE *f = fopen(nombre, "wb");
        if (f) {
            fwrite(&cab, sizeof(cab), 1, f);
            fwrite(&info, sizeof(info), 1, f);
            fwrite(pixeles, tam, 1, f);
            fclose(f);
            ok = 1;
        }
    }

    free(pixeles);
    DeleteObject(bmp);
    DeleteDC(tmp);
    return ok;
}

LRESULT CALLBACK WindowProcedure(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE:
            crear_lienzo(hwnd);
            break;

        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN: {
            int x = LOWORD(lParam), y = HIWORD(lParam);
            if (y < BARRA) {
                int c = click_en_paleta(x, y);
                if (c >= 0) {
                    color_actual = c;
                    InvalidateRect(hwnd, NULL, FALSE);
                }
                break;
            }
            guardar_paso();
            dibujando = (msg == WM_LBUTTONDOWN) ? 1 : 2;
            ultimo.x = x;
            ultimo.y = y;
            trazar_linea(ultimo, ultimo, dibujando == 1 ? colores[color_actual] : RGB(255, 255, 255));
            SetCapture(hwnd);
            InvalidateRect(hwnd, NULL, FALSE);
            break;
        }

        case WM_MOUSEMOVE:
            if (dibujando) {
                POINT p;
                p.x = (short)LOWORD(lParam);
                p.y = (short)HIWORD(lParam);
                trazar_linea(ultimo, p, dibujando == 1 ? colores[color_actual] : RGB(255, 255, 255));
                ultimo = p;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            break;

        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            if (dibujando) {
                dibujando = 0;
                ReleaseCapture();
            }
            break;

        case WM_MOUSEWHEEL:
            if ((short)HIWORD(wParam) > 0) {
                if (grosor < 60) grosor++;
            } else {
                if (grosor > 1) grosor--;
            }
            InvalidateRect(hwnd, NULL, FALSE);
            break;

        case WM_KEYDOWN:
            switch (wParam) {
                case 'C':
                    guardar_paso();
                    limpiar_lienzo();
                    break;
                case 'Z':
                    if (GetKeyState(VK_CONTROL) < 0 && !dibujando) deshacer();
                    break;
                case 'S': {
                    RECT rc;
                    GetClientRect(hwnd, &rc);
                    if (guardar_bmp("dibujo.bmp", rc.right, rc.bottom))
                        MessageBox(hwnd, "Dibujo guardado en dibujo.bmp", "Guardado", MB_OK | MB_ICONINFORMATION);
                    else
                        MessageBox(hwnd, "No se pudo guardar el archivo", "Error", MB_OK | MB_ICONERROR);
                    break;
                }
                case VK_ADD:
                case VK_OEM_PLUS:
                    if (grosor < 60) grosor++;
                    break;
                case VK_SUBTRACT:
                case VK_OEM_MINUS:
                    if (grosor > 1) grosor--;
                    break;
            }
            InvalidateRect(hwnd, NULL, FALSE);
            break;

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);

            HDC mem = CreateCompatibleDC(hdc);
            HBITMAP bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
            HBITMAP viejo = SelectObject(mem, bmp);

            BitBlt(mem, 0, 0, rc.right, rc.bottom, lienzo, 0, 0, SRCCOPY);
            dibujar_barra(mem, rc.right);
            BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);

            SelectObject(mem, viejo);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(hwnd, &ps);
            break;
        }

        case WM_DESTROY:
            DeleteDC(lienzo);
            DeleteObject(lienzo_bmp);
            for (int i = 0; i < cant_pasos; i++)
                DeleteObject(pasos[i]);
            PostQuitMessage(0);
            break;

        default:
            return DefWindowProc(hwnd, msg, wParam, lParam);
    }
    return 0;
}

int WINAPI WinMain(HINSTANCE hThisInstance, HINSTANCE hPrevInstance, LPSTR lpszArgument, int nCmdShow) {
    WNDCLASSEX wc = {0};
    wc.cbSize = sizeof(WNDCLASSEX);
    wc.hInstance = hThisInstance;
    wc.lpszClassName = "PaintBasico";
    wc.lpfnWndProc = WindowProcedure;
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.hIconSm = LoadIcon(NULL, IDI_APPLICATION);
    wc.hCursor = LoadCursor(NULL, IDC_CROSS);

    if (!RegisterClassEx(&wc))
        return 0;

    HWND hwnd = CreateWindowEx(0, "PaintBasico", "Paint basico",
                               WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                               1000, 650, HWND_DESKTOP, NULL, hThisInstance, NULL);

    ShowWindow(hwnd, nCmdShow);

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return (int)msg.wParam;
}
