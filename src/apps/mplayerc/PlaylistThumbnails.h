#pragma once

#include <shobjidl.h>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

// One shell request at a time. Each repaint schedules the first visible
// cache miss, so scrolling never builds a backlog of off-screen work.
class PlaylistThumbnails : public std::enable_shared_from_this<PlaylistThumbnails>
{
	struct Image {
		HBITMAP bitmap = nullptr;
		CRect content{0,0,0,0};

		// Shell providers can return a square bitmap with uneven transparent
		// margins. Measure only alpha padding, never black video pixels.
		void Measure() {
			BITMAP bm={};
			if(!bitmap || !::GetObjectW(bitmap,sizeof(bm),&bm)) return;
			const int width=bm.bmWidth,height=bm.bmHeight;
			content.SetRect(0,0,width,height);
			if(bm.bmBitsPixel!=32 || width<=0 || height<=0 || width>2048 || height>2048) return;
			BITMAPINFO info={};
			info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
			info.bmiHeader.biWidth=width; info.bmiHeader.biHeight=-height;
			info.bmiHeader.biPlanes=1; info.bmiHeader.biBitCount=32;
			info.bmiHeader.biCompression=BI_RGB;
			std::vector<DWORD> pixels(size_t(width)*height);
			HDC dc=::CreateCompatibleDC(nullptr);
			if(!dc) return;
			const int rows=::GetDIBits(dc,bitmap,0,height,pixels.data(),&info,DIB_RGB_COLORS);
			::DeleteDC(dc);
			if(rows!=height) return;
			int left=width,right=0,top=height,bottom=0;
			for(int y=0;y<height;++y) for(int x=0;x<width;++x) {
				if((pixels[y*width+x]>>24)<16) continue;
				left=std::min(left,x); right=std::max(right,x+1);
				top=std::min(top,y); bottom=std::max(bottom,y+1);
			}
			if(right>left && bottom>top) content.SetRect(left,top,right,bottom);
		}
		~Image() { if (bitmap) ::DeleteObject(bitmap); }
	};
	struct Entry {
		std::wstring path;
		std::shared_ptr<Image> image;
		ULONGLONG expires;
	};
	struct Request {
		std::weak_ptr<PlaylistThumbnails> owner;
		int edge;
		std::wstring path;
	};

	std::mutex lock;
	std::list<Entry> cache;
	HWND list;
	bool pending = false;
	size_t capacity = 128;
	int edge = 256;

	static void CALLBACK Extract(PTP_CALLBACK_INSTANCE, void* context)
	{
		std::unique_ptr<Request> request(static_cast<Request*>(context));
		auto image = std::make_shared<Image>();
		if (SUCCEEDED(::CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
			{
				CComPtr<IShellItemImageFactory> factory;
				if (SUCCEEDED(::SHCreateItemFromParsingName(request->path.c_str(), nullptr, IID_PPV_ARGS(&factory)))) {
					factory->GetImage(SIZE{request->edge,request->edge}, SIIGBF_THUMBNAILONLY, &image->bitmap);
				}
			}
			::CoUninitialize();
		}
		image->Measure();
		// The window may have closed or changed modes during extraction.
		if (auto self = request->owner.lock()) {
			std::lock_guard<std::mutex> guard(self->lock);
			self->pending = false;
			if (!self->list) return;
			self->cache.push_front({std::move(request->path), image,
				::GetTickCount64() + (image->bitmap ? 300000 : 30000)});
			while (self->cache.size() > self->capacity) self->cache.pop_back();
			::InvalidateRect(self->list, nullptr, FALSE);
		}
	}

	std::shared_ptr<Image> Lookup(const CStringW& path)
	{
		// Never ask shell extensions to resolve a stream URL or UNC share.
		if (path.GetLength() < 3 || path[1] != L':' || path[2] != L'\\') return {};
		std::lock_guard<std::mutex> guard(lock);
		for (auto it = cache.begin(); it != cache.end(); ++it) {
			if (it->path != path.GetString()) continue;
			if (it->expires <= ::GetTickCount64()) {
				cache.erase(it);
				break;
			}
			cache.splice(cache.begin(), cache, it);
			return cache.front().image;
		}
		if (!pending && list) {
			auto request = new Request{shared_from_this(), edge, path.GetString()};
			pending = !!::TrySubmitThreadpoolCallback(Extract, request, nullptr);
			if (!pending) delete request;
		}
		return {};
	}

public:
	explicit PlaylistThumbnails(HWND hwnd) : list(hwnd) {}
	// Leave a scrolling margin so a dense viewport cannot evict its own
	// first row on every completion. Request smaller images for dense grids.
	void SetViewport(size_t visible) {
		std::lock_guard<std::mutex> guard(lock);
		capacity=std::clamp<size_t>(visible+32,128,2048);
		edge=visible>512 ? 96 : visible>128 ? 160 : 256;
		while(cache.size()>capacity) cache.pop_back();
	}

	void Close() {
		std::lock_guard<std::mutex> guard(lock);
		list = nullptr;
	}

	void Draw(CDC& dc, const CRect& box, const CStringW& path)
	{
		dc.FillSolidRect(box, RGB(27,29,33));
		auto image = Lookup(path);
		CDC source;
		if (image && image->bitmap && !image->content.IsRectEmpty() && source.CreateCompatibleDC(&dc)) {
			const auto& src=image->content;
			const double scale=std::min(double(box.Width())/src.Width(),double(box.Height())/src.Height());
			const int w=std::max(1,int(src.Width()*scale+0.5));
			const int h=std::max(1,int(src.Height()*scale+0.5));
			auto old = ::SelectObject(source.GetSafeHdc(), image->bitmap);
			dc.SetStretchBltMode(HALFTONE);
			::SetBrushOrgEx(dc.GetSafeHdc(), 0, 0, nullptr);
			const BOOL drawn = dc.StretchBlt(box.left + (box.Width()-w)/2, box.top + (box.Height()-h)/2,
				w, h, &source, src.left, src.top, src.Width(), src.Height(), SRCCOPY);
			::SelectObject(source.GetSafeHdc(), old);
			if (drawn) return;
		}
		const auto center = box.CenterPoint();
		const int r = std::max(2, std::min(box.Width(),box.Height())/6);
		POINT play[] = {{center.x-r/2,center.y-r},{center.x+r,center.y},{center.x-r/2,center.y+r}};
		CBrush brush(RGB(151,158,171));
		auto oldBrush = dc.SelectObject(&brush);
		auto oldPen = dc.SelectStockObject(NULL_PEN);
		dc.Polygon(play, 3);
		dc.SelectObject(oldPen);
		dc.SelectObject(oldBrush);
	}
};
