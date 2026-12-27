#include "apple.h"
#include "attachment.h"
#include "guard.h"
#include "phone.h"
#include <QPointer>
#include <QFile>
#include <QFileInfo>
#include <QUuid>
#import <UIKit/UIKit.h>
#import <objc/runtime.h>
#import <PhotosUI/PhotosUI.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

namespace {
UIViewController *presenter() {
    for (UIScene *scene in UIApplication.sharedApplication.connectedScenes) {
        if (![scene isKindOfClass:UIWindowScene.class] ||
            scene.activationState!=UISceneActivationStateForegroundActive) continue;
        for (UIWindow *window in ((UIWindowScene *)scene).windows) {
            if (!window.isKeyWindow) continue;
            UIViewController *top=window.rootViewController;
            while (top.presentedViewController) top=top.presentedViewController;
            return top;
        }
    }
    return nil;
}

bool importFile(NSURL *source,const QString &path,qint64 limit) {
    if (!source.isFileURL) return false;
    const auto name=QString::fromNSString(source.path);
    const QFileInfo info(name);
    if (!info.isFile() || info.isSymLink() || info.size()>limit) return false;
    QFile input(name),output(path);
    if (!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly|QIODevice::NewOnly) ||
        !Apple::protect(path)) return false;
    qint64 count=0;
    for (;;) {
        const auto chunk=input.read(Attachment::chunk);
        if (chunk.isEmpty()) break;
        count+=chunk.size();
        if (count>limit || output.write(chunk)!=chunk.size()) return false;
    }
    return count==info.size() && input.error()==QFileDevice::NoError && output.flush();
}
}

@interface CipherPicker : NSObject<UIDocumentPickerDelegate,PHPickerViewControllerDelegate>
@property(nonatomic,copy) void (^result)(NSURL *,NSString *);
@property(nonatomic) BOOL saving;
@end

@implementation CipherPicker
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)controller {
    self.result(nil,nil);
}
- (void)documentPicker:(UIDocumentPickerViewController *)controller didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
    NSURL *file=urls.firstObject;
    if (!file || self.saving) { self.result(file,nil); return; }
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{
        BOOL access=[file startAccessingSecurityScopedResource];
        NSFileCoordinator *coordinator=[[NSFileCoordinator alloc] initWithFilePresenter:nil];
        __block BOOL delivered=NO;
        [coordinator coordinateReadingItemAtURL:file options:0 error:nil byAccessor:^(NSURL *url) {
            delivered=YES;
            self.result(url,file.lastPathComponent);
        }];
        if (access) [file stopAccessingSecurityScopedResource];
        if (!delivered) self.result(nil,nil);
    });
}
- (void)picker:(PHPickerViewController *)picker didFinishPicking:(NSArray<PHPickerResult *> *)results {
    [picker dismissViewControllerAnimated:YES completion:nil];
    NSItemProvider *provider=results.firstObject.itemProvider;
    if (!provider) { self.result(nil,nil); return; }
    NSString *type=[provider hasItemConformingToTypeIdentifier:UTTypePNG.identifier] ?
        UTTypePNG.identifier : UTTypeJPEG.identifier;
    if (![provider hasItemConformingToTypeIdentifier:type]) type=UTTypeImage.identifier;
    [provider loadFileRepresentationForTypeIdentifier:type completionHandler:^(NSURL *url,NSError *) {
        NSString *suffix=url.pathExtension;
        NSString *name=provider.suggestedName.lastPathComponent.stringByDeletingPathExtension;
        if (!name.length) name=@"Photo";
        self.result(url,[name stringByAppendingPathExtension:suffix.length ? suffix : @"jpg"]);
    }];
}
@end

void Phone::picker(const QString &mime,const QString &name) {
    const bool save=!name.isEmpty();
    if (!save) {
        folder=std::make_shared<QTemporaryDir>(root+"/scratch/job-XXXXXX");
        if (!folder->isValid() || !Apple::protect(folder->path())) {
            reset();
            return emit toast("无法建立受保护的临时目录");
        }
    }
    const auto keep=folder;
    const QPointer<Phone> owner(this);
    const auto token=revision;
    const auto limit=task=="certificate" ? 1024*1024 : task=="qr" ? 4*1024*1024 :
        task=="portrait" ? 8*1024*1024 : Attachment::limit;
    const auto target=path;
    dispatch_async(dispatch_get_main_queue(),^{
    UIViewController *host=presenter();
    if (!host) {
        Apple::post([owner,token] {
            if (!owner || owner->revision!=token) return;
            owner->reset();
            emit owner->toast("请返回应用后重试");
        });
        return;
    }
    CipherPicker *delegate=[CipherPicker new];
    delegate.saving=save;
    delegate.result=^(NSURL *url,NSString *title) {
        const auto file=QString::fromNSString(title);
        const Attachment::Description item{QUuid::createUuid(),QUuid::createUuid(),0,file,"application/octet-stream"};
        const bool valid=item.valid() && !file.isEmpty() && file!="." && file!=".." && !file.contains('/') &&
            !file.contains('\\') && !file.contains(QChar::Null) && file.toUtf8().size()<=255;
        const auto location=valid ? keep->filePath(file) : QString{};
        const bool ok=url && (save || (valid && importFile(url,location,limit)));
        Apple::post([owner,token,url,location,save,ok]{
            if (!owner || owner->revision!=token) return;
            if (!url || owner->guard.locked()) return owner->reset();
            if (!save) owner->path=location;
            owner->imported(ok,save);
        });
    };
    UIViewController *controller=nil;
    if (!save && mime=="image/*") {
        PHPickerConfiguration *config=[PHPickerConfiguration new];
        config.selectionLimit=1;
        config.filter=PHPickerFilter.imagesFilter;
        config.preferredAssetRepresentationMode=PHPickerConfigurationAssetRepresentationModeCompatible;
        PHPickerViewController *photos=[[PHPickerViewController alloc] initWithConfiguration:config];
        photos.delegate=delegate;
        controller=photos;
    } else {
        UIDocumentPickerViewController *files=save ?
            [[UIDocumentPickerViewController alloc] initForExportingURLs:@[[NSURL fileURLWithPath:target.toNSString()]] asCopy:YES] :
            [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[UTTypeData] asCopy:NO];
        files.allowsMultipleSelection=NO;
        files.delegate=delegate;
        controller=files;
    }
    // 系统选择器只弱引用代理，随控制器保留它。
    objc_setAssociatedObject(controller,@selector(picker:didFinishPicking:),delegate,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [host presentViewController:controller animated:YES completion:nil];
    });
    emit changed();
}
