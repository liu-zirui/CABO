#pragma once

#include <Windows.h>
#include <objbase.h>
#include <gdiplus.h>
#include <vector>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "ole32.lib")

class Image {
public:
    Image(HINSTANCE hInstance, int imageBase, int imageCount)
        : images(imageCount), imageStreams(imageCount) {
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
        for (int i = 0; i < images.size(); ++i) {
            delete images[i];
            imageStreams[i]->Release();
        }
        Gdiplus::GdiplusShutdown(gdiplusToken);
    }
    Image(const Image&) = delete;
    Image& operator=(const Image&) = delete;
    Gdiplus::Image* operator[](int index) const {
        return images[index];
    }
private:
    std::vector<Gdiplus::Image*> images;
    std::vector<IStream*> imageStreams;
    ULONG_PTR gdiplusToken{};
};
