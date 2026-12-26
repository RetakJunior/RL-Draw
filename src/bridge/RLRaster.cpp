// SPDX-License-Identifier: GPL-3.0-only
#include "RLCanvasController.h"
#include <QPainter>
#include <cmath>

void RLCanvasController::filter(QString id){
    if(!editable())return;
    auto img=pixels(active());
    if(id=="blur"){
        img=img.scaled((size()/4).expandedTo({1,1}),Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
            .scaled(size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    }else if(id=="invert")img.invertPixels();
    else if(id=="mirror")img=img.mirrored(true,false);
    else if(id=="flip")img=img.mirrored(false,true);
    else if(id=="mosaic")img=img.scaled((size()/16).expandedTo({1,1})).scaled(size());
    else{
        img=img.convertToFormat(QImage::Format_ARGB32);
        for(int y=0;y<img.height();++y){
            auto *row=reinterpret_cast<QRgb*>(img.scanLine(y));
            for(int x=0;x<img.width();++x){
                auto v=row[x]; if(!qAlpha(v))continue;
                int g=qGray(v);
                if(id=="threshold")g=g<128?0:255;
                if(id=="tone")g=g>8*((x%6-3)*(x%6-3)+(y%6-3)*(y%6-3))?255:0;
                row[x]=qRgba(g,g,g,qAlpha(v));
            }
        }
    }
    replace(img,"Filtre");
}

void RLCanvasController::flood(QPoint seed,int tolerance,bool selectOnly){
    if(!bounds().contains(seed)||(!selectOnly&&!editable()))return;
    auto img=(selectOnly?projection(bounds()):pixels(active())).convertToFormat(QImage::Format_ARGB32);
    const int w=img.width(),h=img.height();
    const auto ref=img.pixel(seed);
    QBitArray seen(w*h);
    auto match=[&](int x,int y){
        if(x<0||x>=w||y<0||y>=h||seen.testBit(y*w+x))return false;
        auto v=reinterpret_cast<const QRgb*>(img.constScanLine(y))[x];
        if(!qAlpha(ref)&&!qAlpha(v))return true;
        return std::max({abs(qRed(v)-qRed(ref)),abs(qGreen(v)-qGreen(ref)),abs(qBlue(v)-qBlue(ref)),abs(qAlpha(v)-qAlpha(ref))})<=tolerance;
    };
    QVector<QPoint> queue{seed};
    QPainterPath region;region.setFillRule(Qt::WindingFill);
    QColor ink=color();ink.setAlphaF(brush().opacity/100.);
    while(!queue.isEmpty()){
        auto [x,y]=queue.takeLast();
        if(!match(x,y))continue;
        int left=x;
        while(match(left-1,y))--left;
        bool above=false,below=false;
        auto *row=reinterpret_cast<QRgb*>(img.scanLine(y));
        for(x=left;match(x,y);++x){
            seen.setBit(y*w+x);
            if(!selectOnly)row[x]=ink.rgba();
            bool u=match(x,y-1),v=match(x,y+1);
            if(u&&!above)queue.append({x,y-1});
            if(v&&!below)queue.append({x,y+1});
            above=u;below=v;
        }
        if(selectOnly)region.addRect(left,y,x-left,1);
    }
    if(selectOnly)select(region.simplified());
    else replace(img,"Dolgu");
}
