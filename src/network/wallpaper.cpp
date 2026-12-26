#include "art.h"

#include <QCache>
#include <QMutex>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QPainter>
#include <QPainterPath>
#include <cmath>

namespace {
constexpr int side=360;
constexpr double tau=6.283185307179586;

void spark(QPainter &p,int n) {
    QPainterPath star;
    star.moveTo(0,-n);
    star.quadTo(0,0,n,0);
    star.quadTo(0,0,0,n);
    star.quadTo(0,0,-n,0);
    star.quadTo(0,0,0,-n);
    p.drawPath(star);
}

void sketch(QPainter &p,int tag) {
    QPainterPath path;
    switch (tag) {
    case 0:
        path.moveTo(-5,11);
        path.lineTo(-12,16);
        path.lineTo(-11,7);
        path.cubicTo(-26,-14,5,-23,14,-9);
        path.cubicTo(23,4,8,16,-5,11);
        p.drawArc(QRectF(-6,-8,13,13),40*16,278*16);
        break;
    case 1:
        p.drawRoundedRect(QRectF(-11,-4,22,18),4,4);
        path.moveTo(-7,-4);
        path.cubicTo(-9,-22,9,-22,7,-4);
        p.drawLine(0,3,0,7);
        break;
    case 2:
        p.drawRoundedRect(QRectF(-15,-10,30,21),4,4);
        path.moveTo(-14,-8);
        path.lineTo(0,2);
        path.lineTo(14,-8);
        break;
    case 3:
        p.drawEllipse(QPointF(-6,-4),8,8);
        p.drawEllipse(QPointF(-8,-6),1.6,1.6);
        p.drawLine(0,1,13,14);
        p.drawLine(8,9,11,6);
        p.drawLine(12,13,16,9);
        break;
    case 4:
        path.moveTo(-16,0);
        path.lineTo(14,-14);
        path.lineTo(4,14);
        path.lineTo(-3,5);
        path.closeSubpath();
        path.moveTo(-3,5);
        path.lineTo(14,-14);
        break;
    case 5:
        path.moveTo(-11,8);
        path.cubicTo(-24,5,-16,-8,-10,-5);
        path.cubicTo(-6,-19,11,-12,10,-4);
        path.cubicTo(20,-6,21,8,11,8);
        path.closeSubpath();
        p.drawLine(-4,13,3,13);
        break;
    case 6:
        p.drawPolyline(QPolygon{{-8,-6},{-15,0},{-8,6}});
        p.drawPolyline(QPolygon{{8,-6},{15,0},{8,6}});
        p.drawLine(-3,11,3,-11);
        break;
    case 7:
        path.moveTo(-3,-13);
        path.cubicTo(-27,-1,-4,25,12,6);
        path.cubicTo(0,9,-8,-2,-3,-13);
        p.translate(7,-8);
        spark(p,4);
        p.translate(-7,8);
        break;
    case 8:
        p.drawPolyline(QPolygon{{-19,9},{-5,-11},{9,9},{-19,9}});
        p.drawPolyline(QPolygon{{4,0},{10,-6},{20,9},{9,9}});
        p.drawEllipse(QPoint(9,-13),3,3);
        p.drawLine(-12,14,2,14);
        break;
    case 9:
        path.moveTo(-15,-6);
        path.cubicTo(0,-20,21,-10,14,0);
        path.cubicTo(5,13,-21,13,-15,-6);
        p.drawEllipse(QPoint(0,0),11,11);
        break;
    case 10:
        path.moveTo(0,11);
        path.cubicTo(-24,-4,-7,-16,0,-6);
        path.cubicTo(7,-16,24,-4,0,11);
        break;
    default:
        spark(p,8);
    }
    p.drawPath(path);
}

// 跨边界的图形也绘制在相邻副本中。
void trace(QPainter &p,int variant,const QRect &area) {
    struct Motif { int x,y,tag,tilt; double scale; };
    constexpr Motif motifs[]{
        {14,26,0,-18,1},{85,17,5,11,.82},{177,39,3,-23,1.04},
        {267,6,8,12,.9},{307,72,1,19,.87},{229,96,10,-16,.83},
        {115,77,2,-13,1.12},{44,107,7,12,1.02},{172,133,6,-12,.96},
        {5,181,4,3,1.13},{79,170,1,-21,.83},{122,225,8,-12,1.03},
        {259,167,0,17,1.1},{343,133,2,8,.72},{310,220,5,-14,.92},
        {209,220,4,-6,.88},{42,269,9,-18,1.08},{117,317,0,11,.82},
        {187,294,2,20,1},{253,270,7,-20,.92},{341,299,3,8,.88},
        {213,353,6,18,.72},{289,329,10,13,.76},{55,337,10,-12,.77},
        {55,61,11,12,1},{135,15,11,11,.72},{231,37,11,0,.77},{355,79,11,-10,.8},
        {123,140,11,16,.63},{301,127,11,-17,.9},{34,212,11,-10,.8},{222,151,11,0,.7},
        {168,185,11,-12,1.05},{358,241,11,8,.8},{212,254,11,-13,.75},{89,264,11,18,.67},
        {12,317,11,-16,.8},{151,353,11,20,1},{260,318,11,4,.64},{308,263,11,10,.88}
    };
    constexpr int offset[]={0,7,3,9};
    const auto visible=area.adjusted(-36,-36,36,36);
    for (const auto &item:motifs) {
        if (!visible.contains(item.x,item.y)) continue;
        const auto tag=item.tag==11 ? 11 : (item.tag+offset[variant])%11;
        const auto drift=variant ? (item.y*variant)%7-3 : 0;
        p.save();
        p.translate(item.x+drift,item.y+(item.x*variant)%5);
        p.rotate(item.tilt+drift*3);
        p.scale(item.scale,item.scale);
        sketch(p,tag);
        p.restore();
    }
    p.drawPoints(QPolygon{{76,105},{11,136},{197,83},{318,28},{139,48},{65,212},
        {142,287},{142,193},{207,8},{55,145},{23,68},{299,175},{114,288},{273,214},
        {82,304},{239,206},{167,249},{279,65},{183,335},{61,236},{326,348},{346,185}});
}

void contours(QPainter &p,const QRect &area) {
    const auto visible=area.adjusted(-76,-76,76,76);
    for (const auto center:{QPoint(19,275),QPoint(145,59),QPoint(309,140),QPoint(235,296),QPoint(68,152)}) {
        if (!visible.contains(center)) continue;
        for (int i=0;i<5;++i) {
            QPainterPath line;
            for (int n=0;n<=120;++n) {
                const double a=tau*n/120;
                const double r=(11+i*10)*(1+0.21*std::cos(3*a+center.x())+0.14*std::cos(2*a+center.y()));
                const auto point=center+QPointF(r*std::cos(a),r*0.85*std::sin(a));
                if (!n) line.moveTo(point); else line.lineTo(point);
            }
            p.drawPath(line);
        }
    }
}

void stars(QPainter &p) {
    for (int i=0;i<57;++i) {
        p.save();
        p.translate((37*i+17*i*i+26)%side,(i*19+i*i*11+87)%side);
        if (!(i%5)) spark(p,4+i%4);
        else if (!(i%3)) p.drawEllipse(QPoint(0,0),2,2);
        else p.drawPoint(0,0);
        p.restore();
    }
    for (const auto &points:{QPolygon{{-7,93},{40,126},{86,72},{148,97}},
                             QPolygon{{118,246},{201,213},{226,248},{286,262},{238,316}}}) {
        p.drawPolyline(points);
        for (const auto &point:points) p.drawEllipse(point,4,4);
    }
}

QImage paper(int style,bool dark,bool preview) {
    const int span=style==1 && !preview ? 2 : 1;
    const int size=preview ? side : side*2*span;
    QImage tile(size,size,QImage::Format_ARGB32_Premultiplied);
    tile.fill(Qt::transparent);
    QPainter p(&tile);
    p.setRenderHint(QPainter::Antialiasing);
    if (!preview) p.scale(2,2);
    else if (style==1) {
        p.translate(-side/4,-side/4);
        p.scale(1.5,1.5);
    }
    p.setPen(QPen(QColor(dark?"#bbefdc":"#216b5a"),style==2 ? 1.1 : 1.55,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    for (int x=-1;x<=span;++x) for (int y=-1;y<=span;++y) {
        if (preview && style==1 && (x || y)) continue;
        const QRect area(-x*side,-y*side,span*side,span*side);
        p.save();
        p.translate(x*side,y*side);
        if (style==1) trace(p,(x+2)%2+2*((y+2)%2),area);
        else if (style==2) contours(p,area);
        else stars(p);
        p.restore();
    }
    p.end();
    return tile;
}

class Patterns final : public QQuickImageProvider {
    QMutex mutex;
    QCache<int,QImage> tiles{12*1024};
public:
    Patterns() : QQuickImageProvider(QQuickImageProvider::Image) {}

    QImage requestImage(const QString &id,QSize *size,const QSize &request) override {
        if (id.size()!=2 || id[0]<'1' || id[0]>'3' || (id[1]!='d' && id[1]!='l')) return {};
        const int style=id[0].digitValue();
        const bool dark=id[1]=='d';
        const bool preview=request.isValid();
        const int key=2*style+int(dark)+(preview ? 8 : 0);
        // 只缓存固定图案，图片缓存目标为 12 MiB。
        QMutexLocker lock(&mutex);
        auto *saved=tiles.object(key);
        if (saved) {
            if (size) *size=saved->size();
            return *saved;
        }
        auto image=paper(style,dark,preview);
        if (image.isNull()) return {};
        if (size) *size=image.size();
        tiles.insert(key,new QImage(image),int(image.sizeInBytes()/1024));
        return image;
    }
};
}

void Art::mount(QQmlEngine &engine) {
    engine.addImageProvider("paper",new Patterns);
}

QString Art::wallpaper(int style,bool dark) const {
    if (style<1 || style>3) return {};
    return QStringLiteral("image://paper/")+QString::number(style)+(dark ? "d" : "l");
}
