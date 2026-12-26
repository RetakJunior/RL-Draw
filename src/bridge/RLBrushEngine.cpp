// SPDX-License-Identifier: GPL-3.0-only
#include "RLBrushEngine.h"
#include <KoColor.h>
#include <KoCompositeOpRegistry.h>
#include <QLineF>
#include <algorithm>
#include <cmath>
#include <kis_auto_brush.h>
#include <kis_circle_mask_generator.h>
#include <kis_dab_shape.h>
#include <kis_fixed_paint_device.h>
#include <kis_paint_device.h>
#include <kis_paint_information.h>
#include <kis_painter.h>
#include <optional>
#include <random>

struct RLBrushEngine::Stroke {
    KisAutoBrush tip { new KisCircleMaskGenerator(64, 1, .92, .92, 2, true), 0, 0 };
    std::optional<RLStrokeSample> last;
    QColor ink;
    int width;
    bool erase,alpha;
    RLBrush spec;
    QImage mask;
    std::minstd_rand random{12921};
};

RLBrushEngine::RLBrushEngine() = default;
RLBrushEngine::~RLBrushEngine() = default;

void RLBrushEngine::start(bool eraserEnd,bool alpha,QImage mask)
{
    stroke = std::make_unique<Stroke>();
    stroke->ink = color;
    stroke->spec=settings;stroke->alpha=alpha;stroke->mask=mask;
    stroke->width = diameter;
    stroke->erase = eraser || eraserEnd;
}

QRect RLBrushEngine::paint(KisPaintDeviceSP target, QRect bounds, RLStrokeSample sample)
{
    if (!std::isfinite(sample.position.x()) || !std::isfinite(sample.position.y())
        || !std::isfinite(sample.pressure))
        return { };
    auto &s = *stroke;
    sample.pressure = std::clamp(sample.pressure, 0., 1.);
    if (!s.spec.pressure) sample.pressure=1;
    const auto from = s.last.value_or(sample);
    const QLineF line(from.position, sample.position);
    s.last = sample;
    // Bound interpolation even when the pointer is grabbed far outside the view.
    const QRectF guard = QRectF(bounds).adjusted(-256, -256, 256, 256);
    if (!guard.contains(sample.position) && !guard.contains(from.position))
        return { };
    const double spacing = std::max(0.5, s.width * std::min(from.pressure, sample.pressure) * s.spec.spacing/100.);
    const int steps = int(std::clamp(std::ceil(line.length() / spacing), 1., 16384.));
    KisPainter painter(target);
    if(s.alpha && s.erase)return {};
    painter.setCompositeOpId(s.erase ? COMPOSITE_ERASE : s.spec.mode);
    if(s.alpha)painter.setChannelFlags(target->colorSpace()->channelFlags(true,false));
    painter.setOpacityF(s.spec.opacity*s.spec.flow/10000.);
    KisFixedPaintDeviceSP dab = new KisFixedPaintDevice(target->colorSpace());
    const auto tip=s.spec.tip;
    auto random=[&](){return double(s.random())/s.random.max();};
    QRect dirty;
    for (int i = 1; i <= steps; ++i) {
        const qreal t = qreal(i) / steps;
        QPointF pos = line.pointAt(t);
        const qreal p = std::lerp(from.pressure, sample.pressure, t);
        if (p <= 0 || !guard.contains(pos))
            continue;
        double radius=std::max(1.,p*s.width);
        if(tip==RLBrush::Spray||tip==RLBrush::Star){
            pos+=QPointF(random()-.5,random()-.5)*radius*1.6;
            radius*=tip==RLBrush::Spray?.04+random()*.19:.35+random()*.8;
        }
        if(tip==RLBrush::Pixel)pos=QPointF(qFloor(pos.x())+.5,qFloor(pos.y())+.5);
        const KisDabShape shape(std::max(1.,radius)/64.,tip==RLBrush::Nib?.32:1,tip==RLBrush::Nib?-.7:0);
        const KisPaintInformation info(pos, p, sample.tilt.x(), sample.tilt.y(), 0);
        const QPointF origin = pos - s.tip.hotSpot(shape, info);
        const QPoint topLeft(qFloor(origin.x()), qFloor(origin.y()));
        const QPointF fraction = origin - topLeft;
        QColor pigment=s.ink;
        if(!s.erase&&(s.spec.mix||tip==RLBrush::Smudge)){
            auto source=tip==RLBrush::Smudge?line.pointAt((i-1.)/steps):pos;
            QRgb value;
            target->readBytes(reinterpret_cast<quint8*>(&value),qFloor(source.x()),qFloor(source.y()),1,1);
            double k=tip==RLBrush::Smudge?1:s.spec.mix/100.;
            if(qAlpha(value)){
                auto mix=[&](int a,int b){return qRound(std::lerp(double(a),double(b),k));};
                pigment=QColor(mix(pigment.red(),qRed(value)),mix(pigment.green(),qGreen(value)),mix(pigment.blue(),qBlue(value)));
                if(tip==RLBrush::Smudge)s.ink=pigment;
            }else if(tip==RLBrush::Smudge&&s.ink==color)continue;
        }
        s.tip.mask(dab,KoColor(pigment,target->colorSpace()),shape,info,fraction.x(),fraction.y());
        const QRect dest = QRect(topLeft, dab->bounds().size()).intersected(bounds);
        if (dest.isEmpty())
            continue;
        auto *bits=reinterpret_cast<QRgb*>(dab->data());
        QImage blurred;
        if(tip==RLBrush::Blur){
            auto sub=target->convertToQImage(nullptr,dest);
            blurred=sub.scaled((dest.size()/5).expandedTo({1,1}),Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                    .scaled(dest.size(),Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        }
        for(int y=dest.top();y<=dest.bottom();++y)for(int x=dest.left();x<=dest.right();++x){
            auto &v=bits[(y-topLeft.y())*dab->bounds().width()+x-topLeft.x()];
            double a=qAlpha(v);
            double dx=(x+.5-pos.x())*2/radius,dy=(y+.5-pos.y())*2/radius;
            if(tip==RLBrush::Pixel)a=std::max(abs(dx),abs(dy))<=1?255:0;
            else{
                const double r=std::sqrt(dx*dx+dy*dy);
                if(s.spec.hardness<90)a*=std::clamp((1-r)*100/(100-s.spec.hardness),0.,1.);
                if(tip==RLBrush::Star&&r>.1+.87*std::pow(std::cos(2*std::atan2(dy,dx)),8))a=0;
                if(tip==RLBrush::Bristle)a*=.15+.85*std::pow(std::cos((dy+.1*dx)*17),2);
                if(tip==RLBrush::Blur){
                    QRgb b=blurred.pixel(x-dest.left(),y-dest.top());
                    a*=qAlpha(b)/255.;v=b;
                }
            }
            if(s.spec.texture){
                const unsigned seed=unsigned(x)*1597334677u ^ unsigned(y)*3812015801u;
                const double noise=((seed^(seed>>16))%997)/997.;
                a*=std::max(0.,1.-noise*s.spec.texture*.013);
            }
            if(!s.mask.isNull())a*=s.mask.constScanLine(y)[x]/255.;
            v=(v&0xffffffu)|(quint32(qRound(a))<<24);
        }
        painter.bltFixed(dest.topLeft(), dab, dest.translated(-topLeft));
        dirty |= dest;
    }
    return dirty;
}
