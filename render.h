#pragma once
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dcomp.h>
#include <dwrite.h>
#include <dxgi1_2.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <stdexcept>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
using Microsoft::WRL::ComPtr;
using namespace D2D1;
using std::wstring;

inline void check(HRESULT hr) {
    if (FAILED(hr)) {
        char err[96];
        snprintf(err,sizeof(err),"Windows graphics setup failed (0x%08lX).", (unsigned long)hr);
        throw std::runtime_error(err);
    }
}
struct Resource {
    BYTE *data;
    DWORD size;
    explicit Resource(int id) {
        HRSRC res=FindResourceW(nullptr,MAKEINTRESOURCEW(id),RT_RCDATA);
        if (!res) throw std::runtime_error("Missing Rift asset.");
        data=(BYTE*)LockResource(LoadResource(nullptr,res));
        size=SizeofResource(nullptr,res);
    }
};
struct Frame {
    float x,y,rx,ry;
    float time,reveal,pulse,travel;
    float strength,ballX,ballY,ballSize;
    float tailX,tailY,impact,coverage;
    float aimX,aimY,aimRadius,pad;
};
struct Renderer {
    ComPtr<ID3D11Device> gpu;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IDCompositionDevice> comp;
    ComPtr<IDCompositionTarget> destination;
    ComPtr<IDXGISwapChain1> chain;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11Buffer> uniforms;
    ComPtr<ID3D11ShaderResourceView> rim,pool;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<ID2D1RenderTarget> canvas;
    ComPtr<IDWriteFactory> write;
    ComPtr<ID2D1SolidColorBrush> ink;
    ComPtr<ID2D1Bitmap> cartoon;
    ComPtr<IDWriteTextFormat> label,led,caption;
    int width=0,height=0;

    ComPtr<IWICFormatConverter> decode(int id) {
        Resource png(id);
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> image;
        ComPtr<IWICFormatConverter> pixels;
        check(wic->CreateStream(&stream));
        check(stream->InitializeFromMemory(png.data,png.size));
        check(wic->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,&decoder));
        check(decoder->GetFrame(0,&image));
        check(wic->CreateFormatConverter(&pixels));
        check(pixels->Initialize(image.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,
                                 nullptr,0,WICBitmapPaletteTypeCustom));
        return pixels;
    }
    void texture(int id,ID3D11ShaderResourceView** view) {
        auto png=decode(id);
        D3D11_TEXTURE2D_DESC desc{};
        check(png->GetSize(&desc.Width,&desc.Height));
        desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.ArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
        desc.Usage=D3D11_USAGE_IMMUTABLE;
        desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        std::vector<BYTE> bytes(desc.Width*4*desc.Height);
        check(png->CopyPixels(nullptr,desc.Width*4,bytes.size(),bytes.data()));
        D3D11_SUBRESOURCE_DATA data{bytes.data(),desc.Width*4,0};
        ComPtr<ID3D11Texture2D> tex;
        check(gpu->CreateTexture2D(&desc,&data,&tex));
        check(gpu->CreateShaderResourceView(tex.Get(),nullptr,view));
    }
    ComPtr<ID3DBlob> shader(const char *entry,const char *profile) {
        Resource code(2);
        ComPtr<ID3DBlob> compiled,errors;
        HRESULT res=D3DCompile(code.data,code.size,"portal.hlsl",nullptr,nullptr,entry,profile,
                               D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&compiled,&errors);
        if(FAILED(res) && errors) throw std::runtime_error((char*)errors->GetBufferPointer());
        check(res);
        return compiled;
    }
    ComPtr<IDWriteTextFormat> font(const wchar_t* face,float size, DWRITE_FONT_WEIGHT weight) {
        ComPtr<IDWriteTextFormat> f;
        check(write->CreateTextFormat(face,nullptr,weight,DWRITE_FONT_STYLE_NORMAL,
                                     DWRITE_FONT_STRETCH_NORMAL,size,L"en-us",&f));
        f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        ComPtr<IDWriteInlineObject> ellipsis;
        check(write->CreateEllipsisTrimmingSign(f.Get(),&ellipsis));
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER};
        f->SetTrimming(&trim,ellipsis.Get());
        return f;
    }
    void init(HWND window,int w,int h) {
        width=w; height=h;
        auto makeDevice=[&](D3D_DRIVER_TYPE driver){
            return D3D11CreateDevice(nullptr,driver,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,
                                      D3D11_SDK_VERSION,&gpu,nullptr,&ctx);
        };
        if (FAILED(makeDevice(D3D_DRIVER_TYPE_HARDWARE))) check(makeDevice(D3D_DRIVER_TYPE_WARP));
        ComPtr<IDXGIDevice1> dxgi;
        ComPtr<IDXGIAdapter> adapter;
        ComPtr<IDXGIFactory2> factory;
        check(gpu.As(&dxgi));
        // Keep pointer motion close to the last frame submitted to the compositor.
        dxgi->SetMaximumFrameLatency(1);
        check(dxgi->GetAdapter(&adapter));
        check(adapter->GetParent(IID_PPV_ARGS(&factory)));
        check(DCompositionCreateDevice(dxgi.Get(),IID_PPV_ARGS(&comp)));
        check(comp->CreateTargetForHwnd(window,TRUE,&destination));
        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width=w; desc.Height=h;
        desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count=1;
        desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount=2;
        desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        desc.AlphaMode=DXGI_ALPHA_MODE_PREMULTIPLIED;
        check(factory->CreateSwapChainForComposition(gpu.Get(),&desc,nullptr,&chain));
        ComPtr<IDCompositionVisual> root;
        check(comp->CreateVisual(&root));
        check(root->SetContent(chain.Get()));
        check(destination->SetRoot(root.Get()));
        check(comp->Commit());

        auto vertex=shader("vs","vs_4_0"),pixel=shader("ps","ps_4_0");
        check(gpu->CreateVertexShader(vertex->GetBufferPointer(),vertex->GetBufferSize(),nullptr,&vs));
        check(gpu->CreatePixelShader(pixel->GetBufferPointer(),pixel->GetBufferSize(),nullptr,&ps));
        D3D11_BUFFER_DESC cb{};
        cb.ByteWidth=sizeof(Frame);
        cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        check(gpu->CreateBuffer(&cb,nullptr,&uniforms));
        D3D11_SAMPLER_DESC sample{};
        sample.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sample.AddressU=sample.AddressV=sample.AddressW=D3D11_TEXTURE_ADDRESS_BORDER;
        sample.ComparisonFunc=D3D11_COMPARISON_NEVER;
        check(gpu->CreateSamplerState(&sample,&sampler));

        ComPtr<ID3D11Texture2D> buffer;
        ComPtr<IDXGISurface> surface;
        ComPtr<ID2D1Factory> d2d;
        check(chain->GetBuffer(0,IID_PPV_ARGS(&buffer)));
        check(gpu->CreateRenderTargetView(buffer.Get(),nullptr,&target));
        check(buffer.As(&surface));
        check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,d2d.GetAddressOf()));
        auto props=RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                        PixelFormat(desc.Format,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
        check(d2d->CreateDxgiSurfaceRenderTarget(surface.Get(),&props,&canvas));
        canvas->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        check(canvas->CreateSolidColorBrush(ColorF(0xffffff),&ink));
        check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),(IUnknown**)&write));
        check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic)));
        texture(4,&rim); texture(6,&pool);

        label=font(L"Segoe UI",17,DWRITE_FONT_WEIGHT_SEMI_BOLD);
        caption=font(L"Segoe UI",14,DWRITE_FONT_WEIGHT_SEMI_BOLD);
        led=font(L"Consolas",86,DWRITE_FONT_WEIGHT_BOLD);
    }
    void begin(const Frame& scene) {
        D3D11_VIEWPORT vp{0,0,float(width),float(height),0,1};
        ctx->RSSetViewports(1,&vp);
        ctx->OMSetRenderTargets(1,target.GetAddressOf(),nullptr);
        ctx->UpdateSubresource(uniforms.Get(),0,nullptr,&scene,0,0);
        ctx->PSSetConstantBuffers(0,1,uniforms.GetAddressOf());
        ctx->PSSetSamplers(0,1,sampler.GetAddressOf());
        ID3D11ShaderResourceView *images[]={rim.Get(),pool.Get()};
        ctx->PSSetShaderResources(0,2,images);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vs.Get(),nullptr,0);
        ctx->PSSetShader(ps.Get(),nullptr,0);
        ctx->Draw(3,0);
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        canvas->BeginDraw();
    }
    void end() {
        check(canvas->EndDraw());
        check(chain->Present(1,0));
    }
    // Each scanline of the visible device becomes a hit-test region. Even the
    // transparent corners inside the bitmap rectangle belong to the app below.
    HRGN silhouette(int w,int h) {
        auto bitmap=decode(5);
        ComPtr<IWICBitmapScaler> resized;
        check(wic->CreateBitmapScaler(&resized));
        check(resized->Initialize(bitmap.Get(),w,h,WICBitmapInterpolationModeFant));
        check(canvas->CreateBitmapFromWicBitmap(resized.Get(),nullptr,cartoon.ReleaseAndGetAddressOf()));
        std::vector<BYTE> pixels(w*h*4);
        check(resized->CopyPixels(nullptr,w*4,pixels.size(),pixels.data()));
        HRGN shape=CreateRectRgn(0,0,0,0);
        for(int j=0;j<h;j++) {
            auto alpha=[&](int i){return pixels[4*(j*w+i)+3];};
            int left=0,right=w;
            while(left<w && alpha(left)<28) ++left;
            while(right>left && alpha(right-1)<28) --right;
            if(right>left) {
                HRGN row=CreateRectRgn(left-1,j-1,right+1,j+2);
                CombineRgn(shape,shape,row,RGN_OR);
                DeleteObject(row);
            }
        }
        return shape;
    }
    void text(const wstring& s,IDWriteTextFormat* font,float x,float y,float w,int color,float alpha,float h=44) {
        ink->SetColor(ColorF(color,alpha));
        canvas->DrawText(s.c_str(),s.size(),font,RectF(x-w/2,y-h/2,x+w/2,y+h/2),ink.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void panel(float x,float y,float w,float h,float radius,int color,float alpha) {
        ink->SetColor(ColorF(color,alpha));
        canvas->FillRoundedRectangle(RoundedRect(RectF(x,y,x+w,y+h),radius,radius),ink.Get());
    }
    void flash(RECT r,float t) {
        float fade=std::sin(3.14159f*std::clamp(t,0.f,1.f));
        for(int i=6;i>0;--i){
            ink->SetColor(ColorF(i==1?0xe1ff93:0x72ff08,fade*(i==1?.96f:.115f)));
            canvas->DrawRoundedRectangle(RoundedRect(RectF(r.left+4,r.top+4,r.right-4,r.bottom-4),11,11),ink.Get(),i*3.f);
        }
    }
    void dot(float x,float y,float rx,float ry,int color,float alpha) {
        ink->SetColor(ColorF(color,alpha));
        canvas->FillEllipse(Ellipse(Point2F(x,y),rx,ry),ink.Get());
    }
    void line(float x,float y,float X,float Y,int color,float alpha,float weight) {
        ink->SetColor(ColorF(color,alpha));
        canvas->DrawLine(Point2F(x,y),Point2F(X,Y),ink.Get(),weight);
    }
};
