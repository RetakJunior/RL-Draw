// SPDX-License-Identifier: GPL-3.0-only
#include "RLCanvasController.h"
#include "RLBrushEngine.h"
#include "RLHistoryManager.h"
#include <KisImageBarrierLock.h>
#include <KoColor.h>
#include <KoColorSpaceRegistry.h>
#include <kis_image.h>
#include <kis_painter.h>
#include <kis_undo_adapter.h>
#include <kis_group_layer.h>
#include <kis_paint_device.h>
#include <kis_paint_layer.h>
#include <kis_transparency_mask.h>
#include <kis_pixel_selection.h>
#include <kis_undo_stores.h>
#include <kundo2stack.h>
#include <QPainter>
#include <QImageReader>
#include <QSaveFile>
#include <QFile>
#include <QDataStream>
#include <QBuffer>

namespace {
struct Entry {
    RLLayer info;
    KisPaintLayerSP node;
};
struct Stack {
    QList<Entry> layers;
    int index=0;
};
struct LayerCommand final : KUndo2Command {
    std::function<void(bool)> apply;
    explicit LayerCommand(std::function<void(bool)> f):apply(std::move(f)){}
    void undo() override {apply(false);}
    void redo() override {apply(true);}
};
// RGB8 is BGRA on this little-endian Linux target, matching Qt's unpremultiplied ARGB32.
void writeImage(KisPaintDeviceSP device,const QImage &src){
    QImage img=src.convertToFormat(QImage::Format_ARGB32);
    device->writeBytes(img.constBits(), img.rect());
}
QImage maskImage(QSize size,const QPainterPath &selection){
    if(selection.isEmpty())return {};
    QImage result(size,QImage::Format_Grayscale8);
    result.fill(0);
    QPainter p(&result);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillPath(selection,Qt::white);
    return result;
}
}
struct RLCanvasController::State {
    KisImageSP image;
    RLHistoryManager history;
    RLBrushEngine brush;
    Stack stack;
    QPainterPath selection;
    QImage stencil;
    QRect painted;
    QStringList entries;
    int pos=0,saved=0,solo=-1;
    explicit State(QSize size)
        : image(new KisImage(new KisSurrogateUndoStore,size.width(),size.height(),
        KoColorSpaceRegistry::instance()->rgb8(),QStringLiteral("RL Draw"))),
        history(static_cast<KisSurrogateUndoStore*>(image->undoStore())){
        image->setDefaultProjectionColor(KoColor(Qt::white,image->colorSpace()));
        stack.layers.append(make("Çizim 1",{}));
        image->addNode(current().node);
        image->initialRefreshGraph();
    }
    Entry &current(){return stack.layers[stack.index];}
    Entry make(const QString &name,const QImage &pixels){
        Entry e;
        e.info.name=name;
        e.node=new KisPaintLayer(image,name,255);
        if(!pixels.isNull())writeImage(e.node->paintDevice(),pixels);
        return e;
    }
    // Structural commands retain tile devices. Rebuild the graph in bottom-to-top order.
    void apply(const Stack &next){
        for(auto &e:stack.layers){
            while(e.node->firstChild()) image->removeNode(e.node->firstChild());
            if(e.node->parent())image->removeNode(e.node);
        }
        while(image->rootLayer()->firstChild())image->removeNode(image->rootLayer()->firstChild());
        stack=next;
        solo=-1;
        QString group;
        KisGroupLayerSP folder;
        for(int i=stack.layers.size()-1;i>=0;--i){
            auto &e=stack.layers[i]; const auto &l=e.info;
            if(group!=l.group){
                group=l.group;
                if(!group.isEmpty()){
                    folder=new KisGroupLayer(image,group,255);
                    image->addNode(folder);
                }
            }
            e.node->setName(l.name);
            e.node->setVisible(l.visible);
            e.node->setUserLocked(l.locked);
            e.node->setAlphaLocked(l.alphaLock);
            e.node->setOpacity(qRound(l.opacity*2.55));
            e.node->setCompositeOpId(l.mode);
            e.node->disableAlphaChannel(l.clip);
            image->addNode(e.node,group.isEmpty()?image->rootLayer():folder);
            if(!l.mask.isNull()){
                KisSelectionSP sel=new KisSelection();
                auto px=sel->pixelSelection();
                for(int y=0;y<l.mask.height();++y)
                    px->writeBytes(l.mask.constScanLine(y),0,y,l.mask.width(),1);
                KisTransparencyMaskSP m=new KisTransparencyMask(image,"Maske");
                m->initSelection(sel,e.node);
                image->addNode(m,e.node);
            }
        }
        image->rootLayer()->setDirty(image->bounds());
    }
    void change(Stack next){
        auto previous=stack;
        image->undoAdapter()->addCommand(new LayerCommand([this,previous,next](bool forward){
            apply(forward?next:previous);
        }));
    }
};

RLCanvasController::RLCanvasController(QSize size,QObject *parent)
    :QObject(parent),d(std::make_unique<State>(size)){
    connect(d->image.data(),&KisImage::sigImageUpdated,this,&RLCanvasController::updated,Qt::QueuedConnection);
}
RLCanvasController::~RLCanvasController(){
    cancelStroke();
    d->image->waitForDone();
    d->image->notifyAboutToBeDeleted();
}
QSize RLCanvasController::size() const{return d->image->bounds().size();}
int RLCanvasController::diameter()const{return d->brush.diameter;}
void RLCanvasController::setDiameter(int px){
    d->brush.diameter=std::clamp(px,1,256);
    Q_EMIT brushChanged();
}
QColor RLCanvasController::color()const{return d->brush.color;}
void RLCanvasController::setColor(QColor c){if(c.isValid()){d->brush.color=c;Q_EMIT brushChanged();}}
bool RLCanvasController::eraser()const{return d->brush.eraser;}
void RLCanvasController::setEraser(bool on){d->brush.eraser=on;}
RLBrush &RLCanvasController::brush(){return d->brush.settings;}
bool RLCanvasController::drawing()const{return d->history.active();}
bool RLCanvasController::canUndo()const{return !drawing()&&d->history.canUndo();}
bool RLCanvasController::canRedo()const{return !drawing()&&d->history.canRedo();}
bool RLCanvasController::modified()const{return d->pos!=d->saved||!d->painted.isEmpty();}
QStringList RLCanvasController::history()const{return d->entries;}
int RLCanvasController::cursor()const{return d->pos;}
void RLCanvasController::markSaved(){d->saved=d->pos;Q_EMIT historyChanged();}
void RLCanvasController::record(QString label){
    if(d->saved>d->pos)d->saved=-1;
    d->entries=d->entries.mid(0,d->pos);
    d->entries.append(label);
    ++d->pos;
    Q_EMIT historyChanged(); Q_EMIT layersChanged();
}
void RLCanvasController::beginStroke(RLStrokeSample sample,bool eraserEnd){
    if(drawing()||!editable()||!QRectF(bounds()).contains(sample.position))return;
    d->brush.start(eraserEnd,d->current().info.alphaLock,d->stencil);
    d->history.begin(d->current().node->paintDevice());
    appendStroke(sample);
    Q_EMIT historyChanged();
}
void RLCanvasController::appendStroke(RLStrokeSample sample){
    if(!drawing())return;
    QRect area;
    {KisImageBarrierLock lock(d->image);
     area=d->brush.paint(d->current().node->paintDevice(),bounds(),sample);}
    if(area.isEmpty())return;
    d->painted|=area;
    d->current().node->setDirty(area);
}
void RLCanvasController::endStroke(){
    if(!drawing())return;
    bool commit=!d->painted.isEmpty();
    d->history.finish(d->image,commit);
    d->painted={};
    if(commit)record(eraser()?"Silgi":"Fırça darbesi");
    else Q_EMIT historyChanged();
}
void RLCanvasController::cancelStroke(){
    if(!drawing())return;
    d->history.finish(d->image,false);
    d->current().node->setDirty(d->painted);
    d->painted={};
    Q_EMIT historyChanged();
}
void RLCanvasController::undo(){if(canUndo())seek(d->pos-1);}
void RLCanvasController::redo(){if(canRedo())seek(d->pos+1);}
void RLCanvasController::seek(int step){
    if(drawing()||step<0||step>d->entries.size())return;
    if(d->solo>=0)solo(-1);
    while(d->pos!=step){
        bool forward=d->pos<step;
        d->history.step(d->image,forward);
        d->pos+=forward?1:-1;
    }
    Q_EMIT historyChanged(); Q_EMIT layersChanged();
}
QImage RLCanvasController::projection(QRect area)const{
    area&=bounds(); if(area.isEmpty())return {};
    KisImageReadOnlyBarrierLock lock(d->image);
    return d->image->projection()->convertToQImage(nullptr,area);
}
QImage RLCanvasController::layerPixels(QRect area)const{
    area&=bounds(); if(area.isEmpty())return {};
    KisImageReadOnlyBarrierLock lock(d->image);
    return d->current().node->paintDevice()->convertToQImage(nullptr,area);
}
QImage RLCanvasController::pixels(int i)const{
    KisImageReadOnlyBarrierLock lock(d->image);
    return d->stack.layers.at(i).node->paintDevice()->convertToQImage(nullptr,bounds());
}
QImage RLCanvasController::thumbnail(int i,int edge)const{
    KisImageReadOnlyBarrierLock lock(d->image);
    KisPaintDeviceSP dev=i<0?d->image->projection():d->stack.layers.at(i).node->paintDevice();
    QSize s=size().scaled(edge,edge,Qt::KeepAspectRatio);
    return dev->createThumbnailUncached(std::max(1,s.width()),std::max(1,s.height()),bounds());
}
int RLCanvasController::count()const{return d->stack.layers.size();}
int RLCanvasController::active()const{return d->stack.index;}
void RLCanvasController::activate(int i){
    if(i<0||i>=count()||drawing()||i==active())return;
    d->stack.index=i;
    Q_EMIT layersChanged();
}
RLLayer RLCanvasController::layer(int i)const{return d->stack.layers.at(i).info;}
bool RLCanvasController::editable()const{
    return d->solo<0&&!d->current().info.locked&&d->current().info.visible;
}
QStringList RLCanvasController::blendIds(){
    return {"normal","multiply","screen","overlay","soft_light","hard_light","vivid_light","add","dodge","burn","darken","lighten","diff","color"};
}
void RLCanvasController::setLayer(int i,RLLayer info){
    if(drawing()||i<0||i>=count()||!blendIds().contains(info.mode))return;
    info.opacity=std::clamp(info.opacity,0,100);
    if(!info.mask.isNull()&& (info.mask.size()!=size()||info.mask.format()!=QImage::Format_Grayscale8))return;
    auto next=d->stack;
    next.layers[i].info=info;
    d->change(next); record("Katman özellikleri");
}
void RLCanvasController::addLayer(QString name,QImage pixels){
    if(drawing())return;
    if(name.isEmpty())name=QString("Çizim %1").arg(count()+1);
    auto next=d->stack;
    auto item=d->make(name,pixels.copy(pixels.rect().intersected(bounds())));
    item.info.group=d->current().info.group;
    next.layers.insert(active(),item);
    d->change(next);record("Yeni katman");
}
void RLCanvasController::removeLayer(){
    if(drawing()||count()<=1||d->current().info.locked)return;
    auto next=d->stack;
    next.layers.removeAt(active());
    next.index=std::min(active(),count()-2);
    d->change(next);record("Katmanı sil");
}
void RLCanvasController::duplicate(){
    if(drawing())return;
    auto next=d->stack;
    auto item=d->make("",pixels(active()));
    item.info=d->current().info;item.info.name+=" kopya";
    next.layers.insert(active(),item);d->change(next);record("Katmanı çoğalt");
}
void RLCanvasController::moveLayer(int target){
    if(drawing()||target<0||target>=count()||target==active())return;
    auto next=d->stack;
    next.layers.move(active(),target);
    next.index=target;
    d->change(next);record("Katmanı taşı");
}
void RLCanvasController::folder(){
    auto info=layer(active());
    if(!info.group.isEmpty())info.group.clear();
    else if(active()+1<count()&&!layer(active()+1).group.isEmpty())info.group=layer(active()+1).group;
    else info.group=QString("Grup %1").arg(d->pos+1);
    setLayer(active(),info);
}
void RLCanvasController::maskFromSelection(){
    auto info=layer(active());
    if(info.locked)return;
    if(!info.mask.isNull())info.mask={};
    else if(!d->stencil.isNull())info.mask=d->stencil;
    else info.mask=pixels(active()).convertToFormat(QImage::Format_Alpha8).copy();
    if(info.mask.format()==QImage::Format_Alpha8)info.mask.reinterpretAsFormat(QImage::Format_Grayscale8);
    setLayer(active(),info);
}
void RLCanvasController::mergeDown(){
    if(!editable()||drawing()||active()+1>=count()||layer(active()+1).locked)return;
    auto next=d->stack;
    auto bottom=next.layers[active()+1];
    KisPaintLayerSP merged=new KisPaintLayer(d->image,bottom.info.name,255);
    {
        KisImageReadOnlyBarrierLock lock(d->image);
        KisPainter painter(merged->paintDevice());
        for(const auto &entry:{bottom,d->current()}){
            if(!entry.info.visible)continue;
            painter.setCompositeOpId(entry.info.mode);
            painter.setOpacityF(entry.info.opacity/100.);
            painter.bitBlt(QPoint(),entry.node->projection(),bounds());
        }
    }
    auto item=d->make(bottom.info.name,{});
    item.node=merged;item.info.group=bottom.info.group;
    next.layers[active()]=item;next.layers.removeAt(active()+1);
    d->change(next);record("Aşağı birleştir");
}
void RLCanvasController::solo(int index){
    if(index>=count()||drawing())return;
    d->solo=index;
    for(int i=0;i<count();++i){
        auto &e=d->stack.layers[i];
        e.node->setVisible(index<0?e.info.visible:i==index);
    }
    d->image->rootLayer()->setDirty(bounds());
}
int RLCanvasController::soloIndex()const{return d->solo;}
void RLCanvasController::replace(QImage img,QString label,bool clip){
    if(img.isNull()||img.size()!=size()||drawing()||!editable())return;
    if((clip&&!selection().isEmpty())||d->current().info.alphaLock){
        QImage base=pixels(active());
        QPainter p(&base);
        if(clip&&!selection().isEmpty())p.setClipPath(selection());
        p.setCompositionMode(d->current().info.alphaLock?QPainter::CompositionMode_SourceAtop:QPainter::CompositionMode_Source);
        p.drawImage(QPoint(),img);
        p.end();img=base;
    }
    auto dev=d->current().node->paintDevice();
    d->history.begin(dev);
    {KisImageBarrierLock lock(d->image);writeImage(dev,img);}
    d->history.finish(d->image,true);
    d->current().node->setDirty(bounds());record(label);
}
QPainterPath RLCanvasController::selection()const{return d->selection;}
void RLCanvasController::select(QPainterPath path){
    QPainterPath box;box.addRect(bounds());
    d->selection=path.intersected(box);
    d->stencil=maskImage(size(),d->selection);
    Q_EMIT selectionChanged();
}
QImage RLCanvasController::selectedPixels()const{
    QImage img=pixels(active());
    if(selection().isEmpty())return img;
    auto rect=selection().boundingRect().toAlignedRect().intersected(bounds());
    QImage out(rect.size(),QImage::Format_ARGB32);out.fill(Qt::transparent);
    QPainter p(&out);p.translate(-rect.topLeft());p.setClipPath(selection());p.drawImage(0,0,img);p.end();
    return out;
}
void RLCanvasController::clearPixels(){
    QImage result(size(),QImage::Format_ARGB32);result.fill(Qt::transparent);
    replace(result,"Temizle");
}

// RL Draw v1. Each image is a length-prefixed PNG, independent of tile layout.
namespace {
constexpr quint32 magic=0x524c4401;
bool writePng(QDataStream &out,QImage image){
    QBuffer png;png.open(QIODevice::WriteOnly);
    if(!image.save(&png,"PNG"))return false;
    out << png.data();
    return out.status()==QDataStream::Ok;
}
QImage readPng(QDataStream &in,QSize expected){
    quint32 n;in>>n;
    if(n==0||n>300000000||n>in.device()->bytesAvailable())return {};
    QByteArray bytes(n,Qt::Uninitialized);
    if(in.readRawData(bytes.data(),n)!=n)return {};
    QBuffer buf(&bytes);buf.open(QIODevice::ReadOnly);
    QImageReader reader(&buf,"png");
    if(reader.size()!=expected)return {};
    return reader.read();
}
bool allowed(QSize s){
    return s.width()>0&&s.height()>0&&s.width()<=8192&&s.height()<=8192;
}
}
bool RLCanvasController::save(const QString &path){
    endStroke();
    QSaveFile f(path);
    if(!f.open(QIODevice::WriteOnly)||count()>512)return false;
    QDataStream out(&f);out.setVersion(QDataStream::Qt_6_0);
    out<<magic<<size()<<qint32(count())<<qint32(active());
    for(int i=0;i<count();++i){
        auto l=layer(i);
        out<<l.name<<l.mode<<l.opacity<<l.visible<<l.locked<<l.alphaLock<<l.clip<<l.group<<!l.mask.isNull();
        if(!l.mask.isNull()&&!writePng(out,l.mask))return false;
        if(!writePng(out,pixels(i)))return false;
    }
    if(!f.commit())return false;
    markSaved();return true;
}
RLCanvasController *RLCanvasController::open(const QString &path,QObject *parent){
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly))return nullptr;
    QDataStream in(&f);in.setVersion(QDataStream::Qt_6_0);
    quint32 code=0;in>>code;
    if(code!=magic){
        f.seek(0);
        QImageReader r(&f); r.setAutoTransform(true);
        if(!allowed(r.size()))return nullptr;
        QImage img=r.read();if(img.isNull())return nullptr;
        auto *doc=new RLCanvasController(img.size(),parent);
        writeImage(doc->d->current().node->paintDevice(),img);
        doc->d->current().node->setDirty(doc->bounds());
        return doc;
    }
    QSize size; qint32 n=0,a=0;in>>size>>n>>a;
    if(!allowed(size)||n<1||n>512||a<0||a>=n)return nullptr;
    auto doc=std::make_unique<RLCanvasController>(size,parent);
    Stack stack;stack.index=a;
    auto string=[&](QString &val){
        if(f.bytesAvailable()<4||QDataStream(f.peek(4)).atEnd())return false;
        QDataStream head(f.peek(4));quint32 length=0;head>>length;
        if(length>8192&&length!=0xffffffff)return false;
        in>>val;return in.status()==QDataStream::Ok;
    };
    for(int i=0;i<n;++i){
        RLLayer l;bool has=false;
        if(!string(l.name)||!string(l.mode)||!blendIds().contains(l.mode))return nullptr;
        in>>l.opacity>>l.visible>>l.locked>>l.alphaLock>>l.clip;
        if(!string(l.group)||l.opacity<0||l.opacity>100)return nullptr;
        in>>has;
        if(has){
            l.mask=readPng(in,size).convertToFormat(QImage::Format_Grayscale8);
            if(l.mask.isNull())return nullptr;
        }
        auto img=readPng(in,size);if(img.isNull())return nullptr;
        auto e=doc->d->make(l.name,img);
        e.info=l;stack.layers.append(e);
    }
    {KisImageBarrierLock lock(doc->d->image);doc->d->apply(stack);}
    return doc.release();
}
