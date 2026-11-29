#pragma once

#include <Windows.h>
#include <objbase.h>
#include <gdiplus.h>
#include <vector>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "ole32.lib")

struct Point {
    float x;
    float y;
};

class Image {
public:
    Image(HINSTANCE hInstance, int imageBase, int imageCount)
        : imageBase(imageBase), images(imageCount), imageStreams(imageCount) {
        Gdiplus::GdiplusStartupInput input{};
        Gdiplus::GdiplusStartup(&gdiplusToken, &input, nullptr);
        for (int i = 0; i < imageCount; ++i) {
            HRSRC resource = FindResourceW(hInstance, MAKEINTRESOURCEW(imageBase + i), MAKEINTRESOURCEW(10));
            HGLOBAL loadedResource = LoadResource(hInstance, resource);
            DWORD size = SizeofResource(hInstance, resource);
            const void* data = LockResource(loadedResource);
            HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, size);
            void* buffer = GlobalLock(memory);
            CopyMemory(buffer, data, size);
            GlobalUnlock(memory);
            CreateStreamOnHGlobal(memory, TRUE, &imageStreams[i]);
            images[i] = Gdiplus::Image::FromStream(imageStreams[i]);
        }
    }
    ~Image() {
        EndDraw();
        for (int i = 0; i < images.size(); ++i) {
            delete images[i];
            if (imageStreams[i]) imageStreams[i]->Release();
        }
        Gdiplus::GdiplusShutdown(gdiplusToken);
    }
    Image(const Image&) = delete;
    Image& operator=(const Image&) = delete;
    void BeginDraw(HWND hwnd, HDC hdc, bool flipped) {
        EndDraw();
        RECT rect{};
        GetClientRect(hwnd, &rect);
        width = static_cast<float>(rect.right - rect.left);
        height = static_cast<float>(rect.bottom - rect.top);
        graphics = new Gdiplus::Graphics(hdc);
        graphics->SetPageUnit(Gdiplus::UnitPixel);
        graphics->Clear(Gdiplus::Color(255, 24, 39, 59));
        graphics->SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        Gdiplus::Matrix transform(
            flipped ? -1.0f : 1.0f, 0.0f,
            0.0f, flipped ? -1.0f : 1.0f,
            flipped ? width : 0.0f,
            flipped ? height : 0.0f
        );
        graphics->SetTransform(&transform);
    }
    void Draw(int imageID, Point topLeft, Point bottomRight) {
        int index = imageID - imageBase;
        if (!graphics || index < 0 || index >= static_cast<int>(images.size()) || !images[index]) return;
        graphics->DrawImage(
            images[index],
            topLeft.x * width,
            topLeft.y * height,
            (bottomRight.x - topLeft.x) * width,
            (bottomRight.y - topLeft.y) * height
        );
    }
    void EndDraw() {
        delete graphics;
        graphics = nullptr;
    }
private:
    int imageBase;
    std::vector<Gdiplus::Image*> images;
    std::vector<IStream*> imageStreams;
    ULONG_PTR gdiplusToken{};
    Gdiplus::Graphics* graphics = nullptr;
    float width = 0.0f;
    float height = 0.0f;
};