#include "GameplayHudRenderer.h"
#include "../../../DirectX12/d3dx12.h"

#include <cstdint>
#include <cstring>

#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")

namespace
{
	constexpr LONG TextPadding = 4;
	constexpr UINT MaximumHudPixels = 32 * 1024 * 1024;
	constexpr UINT TextFlags = DT_NOPREFIX | DT_EXPANDTABS;

	struct FHudBox
	{
		const FHudElement* Element;
		RECT Box;
		RECT Visible;
	};

	struct FPixel
	{
		std::uint8_t R, G, B, A;
	};

	struct FTextCanvas
	{
		HDC Context = CreateCompatibleDC(nullptr);

		~FTextCanvas()
		{
			if (Context)
			{
				DeleteDC(Context);
			}
		}
	};

	struct FSelectedTextFont
	{
		FSelectedTextFont(HDC Context, float Height) : Context(Context)
		{
			Font = CreateFontW(-std::lround(Height), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
				OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
			if (Font)
			{
				Previous = SelectObject(Context, Font);
			}
		}

		~FSelectedTextFont()
		{
			if (Previous)
			{
				SelectObject(Context, Previous);
			}
			if (Font)
			{
				DeleteObject(Font);
			}
		}

		HDC Context;
		HFONT Font = nullptr;
		HGDIOBJ Previous = nullptr;
	};

	RECT PlaceBox(const FHudElement& Element, LONG Width, LONG Height, const RECT& Viewport)
	{
		LONG X = Viewport.left + std::lround(Element.X);
		LONG Y = Viewport.top + std::lround(Element.Y);
		if (Element.Anchor == EHudAnchor::TopRight || Element.Anchor == EHudAnchor::BottomRight)
		{
			X = Viewport.right - Width + std::lround(Element.X);
		}
		if (Element.Anchor == EHudAnchor::BottomLeft || Element.Anchor == EHudAnchor::BottomRight)
		{
			Y = Viewport.bottom - Height + std::lround(Element.Y);
		}
		if (Element.Anchor == EHudAnchor::Center)
		{
			X += (Viewport.right - Viewport.left - Width) / 2;
			Y += (Viewport.bottom - Viewport.top - Height) / 2;
		}
		return { X, Y, X + Width, Y + Height };
	}

	void Blend(FPixel& Pixel, const FPixel& Color)
	{
		const unsigned Remainder = 255 - Color.A;
		const auto BlendChannel = [&](unsigned Destination, unsigned Source)
		{
			return static_cast<std::uint8_t>((Source * Color.A + Destination * Remainder + 127) / 255);
		};
		Pixel.R = BlendChannel(Pixel.R, Color.R);
		Pixel.G = BlendChannel(Pixel.G, Color.G);
		Pixel.B = BlendChannel(Pixel.B, Color.B);
		Pixel.A = BlendChannel(Pixel.A, 255);
	}

	void Fill(std::vector<FPixel>& Pixels, const RECT& Bounds, const RECT& Box, const FPixel& Color)
	{
		RECT Area{};
		if (!IntersectRect(&Area, &Bounds, &Box))
		{
			return;
		}
		const auto Stride = Bounds.right - Bounds.left;
		for (LONG Y = Area.top; Y < Area.bottom; ++Y)
		{
			auto* Row = Pixels.data() + size_t(Y - Bounds.top) * Stride;
			for (LONG X = Area.left; X < Area.right; ++X)
			{
				Blend(Row[X - Bounds.left], Color);
			}
		}
	}

	bool DrawLabel(HDC Context, const FHudBox& Item, const RECT& Bounds, std::vector<FPixel>& Pixels)
	{
		const LONG Width = Item.Visible.right - Item.Visible.left;
		const LONG Height = Item.Visible.bottom - Item.Visible.top;
		const FSelectedTextFont Font(Context, Item.Element->Height);
		if (!Font.Previous)
		{
			return false;
		}
		BITMAPINFO Info{};
		Info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		Info.bmiHeader.biWidth = Width;
		Info.bmiHeader.biHeight = -Height;
		Info.bmiHeader.biPlanes = 1;
		Info.bmiHeader.biBitCount = 32;
		Info.bmiHeader.biCompression = BI_RGB;
		void* Data = nullptr;
		const HBITMAP Bitmap = CreateDIBSection(Context, &Info, DIB_RGB_COLORS, &Data, nullptr, 0);
		if (!Bitmap)
		{
			return false;
		}
		const HGDIOBJ Previous = SelectObject(Context, Bitmap);
		if (!Previous || !Data)
		{
			if (Previous)
			{
				SelectObject(Context, Previous);
			}
			DeleteObject(Bitmap);
			return false;
		}

		std::memset(Data, 0, size_t(Width) * Height * 4);
		RECT TextBox{ Item.Box.left + TextPadding - Item.Visible.left, Item.Box.top + TextPadding - Item.Visible.top,
			Item.Box.right - TextPadding - Item.Visible.left, Item.Box.bottom - TextPadding - Item.Visible.top };
		SetTextColor(Context, RGB(255, 255, 255));
		SetBkColor(Context, RGB(0, 0, 0));
		SetBkMode(Context, TRANSPARENT);
		const auto& Text = Item.Element->Text;
		DrawTextW(Context, Text.data(), static_cast<int>(Text.size()), &TextBox, TextFlags | DT_NOCLIP);
		GdiFlush();

		const bool bButton = Item.Element->Type == EHudElementType::Button;
		const FPixel Background = bButton
			? (Item.Element->bFocused ? FPixel{ 20, 100, 156, 255 } : FPixel{ 31, 48, 70, 240 })
			: FPixel{ 13, 21, 33, 212 };
		Fill(Pixels, Bounds, Item.Visible, Background);
		const auto* Mask = static_cast<const std::uint8_t*>(Data);
		const auto Stride = Bounds.right - Bounds.left;
		for (LONG Y = 0; Y < Height; ++Y)
		{
			auto* Row = Pixels.data() + size_t(Item.Visible.top + Y - Bounds.top) * Stride +
				Item.Visible.left - Bounds.left;
			for (LONG X = 0; X < Width; ++X)
			{
				Blend(Row[X], { 255, 255, 255, Mask[(size_t(Y) * Width + X) * 4 + 1] });
			}
		}
		SelectObject(Context, Previous);
		DeleteObject(Bitmap);
		return true;
	}

	void DrawBar(const FHudBox& Item, const RECT& Bounds, std::vector<FPixel>& Pixels)
	{
		Fill(Pixels, Bounds, Item.Visible, { 22, 37, 56, 235 });
		const LONG Inset = (Item.Box.right - Item.Box.left >= 4 && Item.Box.bottom - Item.Box.top >= 4) ? 1 : 0;
		RECT FillBox{ Item.Box.left + Inset, Item.Box.top + Inset, Item.Box.right - Inset, Item.Box.bottom - Inset };
		FillBox.right = FillBox.left + std::lround((FillBox.right - FillBox.left) * Item.Element->Progress);
		Fill(Pixels, Bounds, FillBox, { 79, 205, 255, 255 });
	}

	HRESULT Rasterize(const FGameplayHud& Hud, const RECT& Viewport, RECT& Bounds, std::vector<FPixel>& Pixels)
	{
		const FTextCanvas Canvas;
		std::vector<FHudBox> Items;
		for (const auto& Element : Hud.GetElements())
		{
			LONG Width = std::lround(Element.Width);
			LONG Height = std::lround(Element.Height);
			if (Element.Type != EHudElementType::Progress)
			{
				if (Element.Text.empty())
				{
					continue;
				}
				if (!Canvas.Context)
				{
					return E_FAIL;
				}
				const FSelectedTextFont Font(Canvas.Context, Element.Height);
				RECT TextBox{};
				if (!Font.Previous || !DrawTextW(Canvas.Context, Element.Text.data(), static_cast<int>(Element.Text.size()),
					&TextBox, TextFlags | DT_CALCRECT))
				{
					return E_FAIL;
				}
				Width = TextBox.right - TextBox.left + 2 * TextPadding;
				Height = TextBox.bottom - TextBox.top + 2 * TextPadding;
			}
			const RECT Box = PlaceBox(Element, Width, Height, Viewport);
			RECT Visible{};
			if (IntersectRect(&Visible, &Box, &Viewport))
			{
				Items.push_back({&Element, Box, Visible});
				UnionRect(&Bounds, &Bounds, &Visible);
			}
		}
		const auto PixelCount = size_t(Bounds.right - Bounds.left) * (Bounds.bottom - Bounds.top);
		if (PixelCount > MaximumHudPixels)
		{
			return E_OUTOFMEMORY;
		}
		Pixels.resize(PixelCount);
		for (const auto& Item : Items)
		{
			if (Item.Element->Type == EHudElementType::Progress)
			{
				DrawBar(Item, Bounds, Pixels);
			}
			else if (!DrawLabel(Canvas.Context, Item, Bounds, Pixels))
			{
				return E_FAIL;
			}
		}
		return S_OK;
	}
}

HRESULT FGameplayHudRenderer::Prepare(const FGameplayHud& Hud, ID3D12Device& Device,
	ID3D12GraphicsCommandList& Commands, D3D12_CPU_DESCRIPTOR_HANDLE View, const RECT& Viewport)
{
	const auto& Elements = Hud.GetElements();
	if (EqualRect(&Viewport, &PreviousViewport) && Elements == PreviousElements)
	{
		return S_OK;
	}
	RECT NewBounds{};
	std::vector<FPixel> Pixels;
	const HRESULT RasterResult = Rasterize(Hud, Viewport, NewBounds, Pixels);
	if (FAILED(RasterResult))
	{
		return RasterResult;
	}
	if (!Pixels.empty())
	{
		const UINT TextureWidth = NewBounds.right - NewBounds.left;
		const UINT TextureHeight = NewBounds.bottom - NewBounds.top;
		const auto TextureDesc = CD3DX12_RESOURCE_DESC::Tex2D(TextureFormat, TextureWidth, TextureHeight, 1, 1);
		D3D12_PLACED_SUBRESOURCE_FOOTPRINT Footprint{};
		UINT64 UploadSize = 0;
		Device.GetCopyableFootprints(&TextureDesc, 0, 1, 0, &Footprint, nullptr, nullptr, &UploadSize);

		const bool bAllocate = !Texture || Texture->GetDesc().Width != TextureWidth || Texture->GetDesc().Height != TextureHeight;
		auto Destination = Texture;
		auto Staging = Upload;
		if (bAllocate)
		{
			const CD3DX12_HEAP_PROPERTIES DefaultHeap(D3D12_HEAP_TYPE_DEFAULT);
			const CD3DX12_HEAP_PROPERTIES UploadHeap(D3D12_HEAP_TYPE_UPLOAD);
			HRESULT Result = Device.CreateCommittedResource(&DefaultHeap, D3D12_HEAP_FLAG_NONE, &TextureDesc,
				D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(Destination.ReleaseAndGetAddressOf()));
			if (FAILED(Result))
			{
				return Result;
			}
			const auto UploadDesc = CD3DX12_RESOURCE_DESC::Buffer(UploadSize);
			Result = Device.CreateCommittedResource(&UploadHeap, D3D12_HEAP_FLAG_NONE, &UploadDesc,
				D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(Staging.ReleaseAndGetAddressOf()));
			if (FAILED(Result))
			{
				return Result;
			}
		}

		void* Data = nullptr;
		const D3D12_RANGE ReadRange{0, 0};
		const HRESULT MapResult = Staging->Map(0, &ReadRange, &Data);
		if (FAILED(MapResult))
		{
			return MapResult;
		}
		const auto* Source = reinterpret_cast<const std::uint8_t*>(Pixels.data());
		auto* StagingRow = static_cast<std::uint8_t*>(Data) + Footprint.Offset;
		const auto SourceStride = size_t(TextureWidth) * sizeof(FPixel);
		for (UINT Y = 0; Y < TextureHeight; ++Y)
		{
			std::memcpy(StagingRow + size_t(Y) * Footprint.Footprint.RowPitch, Source + size_t(Y) * SourceStride, SourceStride);
		}
		Staging->Unmap(0, nullptr);

		// The composition path waits for the previous frame before reusing or replacing these resources.
		if (!bAllocate)
		{
			const auto ToCopy = CD3DX12_RESOURCE_BARRIER::Transition(Destination.Get(),
				D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
			Commands.ResourceBarrier(1, &ToCopy);
		}
		const CD3DX12_TEXTURE_COPY_LOCATION From(Staging.Get(), Footprint);
		const CD3DX12_TEXTURE_COPY_LOCATION To(Destination.Get(), 0);
		Commands.CopyTextureRegion(&To, 0, 0, 0, &From, nullptr);
		const auto ToSample = CD3DX12_RESOURCE_BARRIER::Transition(Destination.Get(),
			D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
		Commands.ResourceBarrier(1, &ToSample);
		if (bAllocate)
		{
			Device.CreateShaderResourceView(Destination.Get(), nullptr, View);
			Texture = std::move(Destination);
			Upload = std::move(Staging);
		}
	}
	ScreenBounds = NewBounds;
	PreviousElements = Elements;
	PreviousViewport = Viewport;
	return S_OK;
}
