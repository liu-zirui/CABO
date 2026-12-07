#pragma once

#include <Windows.h>
#include <cmath>
#include <vector>

#pragma comment(lib, "gdi32.lib")

struct Point {
    float x;
    float y;
};

class Image {
public:
    Image(HINSTANCE hInstance, int imageBase, int imageCount)
        : imageBase(imageBase), images(imageCount) {
        for (int i = 0; i < imageCount; ++i) {
            images[i] = static_cast<HBITMAP>(LoadImageW(
                hInstance, MAKEINTRESOURCEW(imageBase + i),
                IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION
            ));
        }
    }
    ~Image() {
        EndDraw();
        for (HBITMAP image : images) {
            if (image) DeleteObject(image);
        }
    }
    Image(const Image&) = delete;
    Image& operator=(const Image&) = delete;
    HDC BeginDraw(HWND hwnd, HDC hdc, bool flipped) {
        EndDraw();
        RECT rect{};
        if (!hdc || !GetClientRect(hwnd, &rect)) return nullptr;
        width = rect.right - rect.left;
        height = rect.bottom - rect.top;
        if (width <= 0 || height <= 0) return nullptr;
        this->flipped = flipped;
        bufferDC = CreateCompatibleDC(hdc);
        imageDC = CreateCompatibleDC(hdc);
        buffer = CreateCompatibleBitmap(hdc, width, height);
        if (!bufferDC || !imageDC || !buffer) {
            EndDraw();
            return nullptr;
        }
        oldBuffer = SelectObject(bufferDC, buffer);
        if (!oldBuffer || oldBuffer == HGDI_ERROR) {
            oldBuffer = nullptr;
            EndDraw();
            return nullptr;
        }
        targetDC = hdc;
        SetStretchBltMode(bufferDC, HALFTONE);
        SetBrushOrgEx(bufferDC, 0, 0, nullptr);
        HBRUSH brush = CreateSolidBrush(RGB(24, 39, 59));
        if (brush) {
            FillRect(bufferDC, &rect, brush);
            DeleteObject(brush);
        }
        return bufferDC;
    }
    void Draw(int imageID, Point topLeft, Point bottomRight) {
        int index = imageID - imageBase;
        if (!targetDC || index < 0 || index >= static_cast<int>(images.size()) || !images[index]) return;
        BITMAP bitmap{};
        if (!GetObjectW(images[index], sizeof(bitmap), &bitmap)) return;
        int left = static_cast<int>(std::lround(topLeft.x * width));
        int top = static_cast<int>(std::lround(topLeft.y * height));
        int right = static_cast<int>(std::lround(bottomRight.x * width));
        int bottom = static_cast<int>(std::lround(bottomRight.y * height));
        int w = right - left;
        int h = bottom - top;
        if (w <= 0 || h <= 0) return;
        HGDIOBJ oldImage = SelectObject(imageDC, images[index]);
        if (!oldImage || oldImage == HGDI_ERROR) return;
        StretchBlt(bufferDC, left, top, w, h,
            imageDC, 0, 0, bitmap.bmWidth, bitmap.bmHeight, SRCCOPY);
        SelectObject(imageDC, oldImage);
    }
    static void Present(HDC target, HDC source, int w, int h, bool flipped) {
        if (flipped) {
            int oldMode = SetStretchBltMode(target, COLORONCOLOR);
            StretchBlt(target, 0, 0, w, h, source, w, h, -w, -h, SRCCOPY);
            if (oldMode) SetStretchBltMode(target, oldMode);
        }
        else BitBlt(target, 0, 0, w, h, source, 0, 0, SRCCOPY);
    }
    void EndDraw() {
        if (targetDC) Present(targetDC, bufferDC, width, height, flipped);
        if (oldBuffer) SelectObject(bufferDC, oldBuffer);
        if (bufferDC) DeleteDC(bufferDC);
        if (imageDC) DeleteDC(imageDC);
        if (buffer) DeleteObject(buffer);
        targetDC = nullptr;
        bufferDC = nullptr;
        imageDC = nullptr;
        buffer = nullptr;
        oldBuffer = nullptr;
    }
private:
    int imageBase;
    std::vector<HBITMAP> images;
    HDC targetDC = nullptr;
    HDC bufferDC = nullptr;
    HDC imageDC = nullptr;
    HBITMAP buffer = nullptr;
    HGDIOBJ oldBuffer = nullptr;
    int width = 0;
    int height = 0;
    bool flipped = false;
};
