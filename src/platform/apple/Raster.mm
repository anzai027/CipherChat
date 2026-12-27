#include "raster.h"
#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#include <memory>

namespace {
template <typename T> auto owned(T value) {
    auto release=[](T ref){ if (ref) CFRelease(ref); };
    return std::unique_ptr<std::remove_pointer_t<T>,decltype(release)>(value,release);
}

QByteArray encode(CGImageRef image) {
    NSMutableData *out=[NSMutableData data];
    auto dest=owned(CGImageDestinationCreateWithData((__bridge CFMutableDataRef)out,CFSTR("public.png"),1,nullptr));
    if (!dest || !image) return {};
    CGImageDestinationAddImage(dest.get(),image,nullptr);
    if (!CGImageDestinationFinalize(dest.get()) || out.length>128*1024) return {};
    return QByteArray::fromNSData(out);
}
}

QByteArray Raster::convert(Task type,const QByteArray &bytes,int width,int height) {
    @autoreleasepool {
        if (bytes.isEmpty() || bytes.size()>8*1024*1024) return {};
        auto gray=owned(CGColorSpaceCreateDeviceGray());
        if (type==Encode) {
            if (width!=288 || height!=288 || bytes.size()!=width*height) return {};
            auto provider=owned(CGDataProviderCreateWithCFData((__bridge CFDataRef)bytes.toNSData()));
            auto image=owned(CGImageCreate(width,height,8,8,width,gray.get(),kCGImageAlphaNone,provider.get(),
                nullptr,false,kCGRenderingIntentDefault));
            return encode(image.get());
        }
        auto source=owned(CGImageSourceCreateWithData((__bridge CFDataRef)bytes.toNSData(),nullptr));
        if (!source || CGImageSourceGetCount(source.get())!=1 ||
            CGImageSourceGetStatus(source.get())!=kCGImageStatusComplete) return {};
        NSDictionary *props=CFBridgingRelease(CGImageSourceCopyPropertiesAtIndex(source.get(),0,nullptr));
        const auto w=[props[(__bridge id)kCGImagePropertyPixelWidth] longLongValue];
        const auto h=[props[(__bridge id)kCGImagePropertyPixelHeight] longLongValue];
        const auto limit=type==Scan ? 2048 : 4096;
        if (w<=0 || h<=0 || w>limit || h>limit || w*h>4194304) return {};
        const int maximum=type==Scan ? 2048 : type==Portrait ? 768 : 248;
        NSDictionary *options=@{
            (__bridge id)kCGImageSourceCreateThumbnailFromImageAlways:@YES,
            (__bridge id)kCGImageSourceCreateThumbnailWithTransform:@YES,
            (__bridge id)kCGImageSourceShouldCacheImmediately:@YES,
            (__bridge id)kCGImageSourceThumbnailMaxPixelSize:@(maximum)
        };
        auto image=owned(CGImageSourceCreateThumbnailAtIndex(source.get(),0,(__bridge CFDictionaryRef)options));
        if (!image || CGImageSourceGetStatusAtIndex(source.get(),0)!=kCGImageStatusComplete) return {};
        const int x=int(CGImageGetWidth(image.get())),y=int(CGImageGetHeight(image.get()));
        if (!x || !y || x>maximum || y>maximum) return {};
        if (type==Check) return QByteArray("ok");
        if (type==Scan) {
            QByteArray data(8+x*y,'\0');
            qToBigEndian<quint32>(x,data.data());
            qToBigEndian<quint32>(y,data.data()+4);
            auto ctx=owned(CGBitmapContextCreate(data.data()+8,x,y,8,x,gray.get(),kCGImageAlphaNone));
            if (!ctx) return {};
            CGContextDrawImage(ctx.get(),CGRectMake(0,0,x,y),image.get());
            return data;
        }
        const auto portrait=type==Portrait;
        const double factor=portrait ? 192.0/qMin(x,y) : qMin(1.0,qMin(248.0/x,156.0/y));
        const int a=portrait ? 192 : qMax(1,qRound(x*factor)),b=portrait ? 192 : qMax(1,qRound(y*factor));
        auto rgb=owned(CGColorSpaceCreateDeviceRGB());
        auto ctx=owned(CGBitmapContextCreate(nullptr,a,b,8,4*a,rgb.get(),kCGImageAlphaPremultipliedLast));
        if (!ctx) return {};
        CGContextSetInterpolationQuality(ctx.get(),kCGInterpolationHigh);
        if (portrait) {
            CGContextAddEllipseInRect(ctx.get(),CGRectMake(0,0,a,b));
            CGContextClip(ctx.get());
        }
        const auto rect=portrait ? CGRectMake((a-x*factor)/2,(b-y*factor)/2,x*factor,y*factor) : CGRectMake(0,0,a,b);
        CGContextDrawImage(ctx.get(),rect,image.get());
        auto result=owned(CGBitmapContextCreateImage(ctx.get()));
        return encode(result.get());
    }
}
