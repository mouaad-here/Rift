#pragma once
#include "render.h"
inline float clamp01(float t) {return std::clamp(t,0.f,1.f);}
inline float ease(float t) {t=clamp01(t);return t*t*(3-2*t);}

// All drawing uses device pixels relative to the virtual desktop. The clicked
// center stays independent of the device, including on a secondary monitor.
struct Layout {
    int dw=0,dh=0,rx=0,ry=0,x=0,y=0,dx=0,dy=0;
    int left=0,top=0;
    float scale=1;
    HRGN contour=nullptr;
    ~Layout() {if(contour)DeleteObject(contour);}
    void configure(Renderer& g,int span,int radius) {
        dw=span;
        scale=dw/1312.f;
        dh=std::lround(scale*1199);
        rx=radius;ry=std::lround(radius*.655f);
        if(contour) DeleteObject(contour);
        contour=g.silhouette(dw,dh);
    }
    void position(POINT& anchor,const RECT& work) {
        anchor.x=std::clamp(anchor.x,work.left,std::max(work.left,work.right-dw));
        anchor.y=std::clamp(anchor.y,work.top,std::max(work.top,work.bottom-dh));
        dx=anchor.x-left;dy=anchor.y-top;
    }
    POINT outlet() const {
        return {LONG(dx+scale*204),LONG(dy+scale*488)};
    }
    void mask(HWND overlay,bool portal,bool aiming=false,const RECT* transit=nullptr) const {
        HRGN shape=CreateRectRgn(0,0,0,0);
        CombineRgn(shape,contour,nullptr,RGN_COPY);
        OffsetRgn(shape,dx,dy);
        if(aiming) {
            SetRectRgn(shape,0,0,GetSystemMetrics(SM_CXVIRTUALSCREEN),GetSystemMetrics(SM_CYVIRTUALSCREEN));
        } else if(transit) {
            HRGN extra=CreateRectRgnIndirect(transit);
            CombineRgn(shape,shape,extra,RGN_OR);
            DeleteObject(extra);
        } else if(portal) {
            int w=int(rx*1.11f),h=int(ry*1.11f);
            HRGN ellipse=CreateEllipticRgn(x-w,y-h,x+w+1,y+h+1);
            CombineRgn(shape,shape,ellipse,RGN_OR);
            DeleteObject(ellipse);
        }
        if(!SetWindowRgn(overlay,shape,FALSE)) DeleteObject(shape);
    }
    bool onDevice(POINT p) const {return PtInRegion(contour,p.x-left-dx,p.y-top-dy);}
    bool onDial(POINT p) const {
        float X=(p.x-left-dx)/scale,Y=(p.y-top-dy)/scale;
        return std::hypot((X-786)/126.f,(Y-641)/95.f)<1;
    }
    void landingMask(HWND window,RECT rect) const {
        HRGN shape=CreateRectRgn(0,0,0,0);
        CombineRgn(shape,contour,nullptr,RGN_COPY);
        OffsetRgn(shape,dx,dy);
        HRGN outer=CreateRectRgn(rect.left-9,rect.top-9,rect.right+9,rect.bottom+9);
        HRGN inner=CreateRectRgn(rect.left+15,rect.top+15,rect.right-15,rect.bottom-15);
        CombineRgn(outer,outer,inner,RGN_DIFF);
        CombineRgn(shape,shape,outer,RGN_OR);
        DeleteObject(outer);DeleteObject(inner);
        if(!SetWindowRgn(window,shape,FALSE))DeleteObject(shape);
    }
    void title(Renderer& g,const wstring& name,bool centered=false) const {
        float w=std::min(460.f,rx*1.42f),cy=centered || ry<110?float(y):y+ry*.46f;
        g.panel(x-w*.5f,cy-17,w,34,12,0x01100b,.89f);
        g.text(name,g.label.Get(),x,cy,w-22,0xf4ffe9,1,27);
    }
    void slime(Renderer& g,float age) const {
        float f=clamp01(age/.72f);
        for(int i=0;i<15;i++){
            float a=i*2.39996f;
            float speed=.43f+.46f*std::abs(std::sin(i*4.8f));
            float dx=x+std::cos(a)*rx*speed*ease(f*1.8f);
            float dy=y+ry*(std::sin(a)*speed*ease(f*1.8f)-f*.65f+1.1f*f*f);
            float s=(4+i%5*2)*(1-ease((f-.54f)/.46f));
            if(s<.2f)continue;
            g.dot(dx,dy,s,s*(1+f),0x258817,1);
            g.dot(dx,dy-1,s*.83f,s*(.8f+f),0xabff09,1);
            g.dot(dx-s*.25f,dy-s*.4f,s*.22f,s*.32f,0xfaffca,1);
        }
    }
    void draw(Renderer& g,const Frame& scene,float angle,const wstring& code) const {
        float visible=1-ease(scene.travel/.23f);
        if(visible<=0)return;
        auto mat=Matrix3x2F::Scale(scale,scale)*Matrix3x2F::Translation(float(dx),float(dy));
        g.canvas->SetTransform(mat);
        g.canvas->DrawBitmap(g.cartoon.Get(),RectF(0,0,1312,1199),visible);
        float cx=418,cy=222;
        float charge=(.45f+.17f*std::sin(scene.time*4)+.48f*scene.pulse+scene.ballSize*.045f)*visible;
        for(int j=1;j<=7;j++)g.dot(cx,cy,26+j*13,26+j*13,0xf6ff9f,.095f*charge);
        float sn=std::sin(angle),cs=std::cos(angle);
        g.line(786+sn*48,626-cs*26,786+sn*91,626-cs*48,0xddff9c,visible,16);
        g.dot(786+sn*91,626-cs*48,8,6,0xddff9c,visible);
        g.canvas->SetTransform(Matrix3x2F(1,-.241f,.83f,.72f,619,528)*mat);
        D2D1_MATRIX_3X2_F lcd{};
        g.canvas->GetTransform(&lcd);
        float stretch=std::min(1.04f,5.8f/std::max(1.f,float(code.size())));
        g.canvas->SetTransform(Matrix3x2F::Scale(stretch,1.11f)*lcd);
        g.text(code,g.led.Get(),0,0,400,0x1c080b,visible,108);
        g.canvas->SetTransform(Matrix3x2F::Identity());
    }
};
