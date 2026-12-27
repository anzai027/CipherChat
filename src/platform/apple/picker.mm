#include "apple.h"
#include "attachment.h"
#include "guard.h"
#include "phone.h"
#include <atomic>
#include <QPointer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QUuid>
#import <UIKit/UIKit.h>
#import <objc/runtime.h>
#import <PhotosUI/PhotosUI.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

namespace Apple {
struct Picker {
    std::atomic_bool closed{false};
    __weak UIViewController *controller=nil;
};
}

namespace {
// 只在主线程关闭本次选择器，避免干扰新打开的系统窗口。
void closeDialog(const std::shared_ptr<Apple::Picker> &dialog) {
    UIViewController *controller=dialog->controller;
    UIViewController *host=controller.presentingViewController;
    if (controller && host && host.presentedViewController==controller &&
        !controller.isBeingDismissed && !controller.isBeingPresented) {
        [host dismissViewControllerAnimated:NO completion:nil];
    }
}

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
@property(nonatomic,copy) void (^result)(NSArray<NSString *> *,BOOL);
@property(nonatomic,copy) NSString *directory;
@property(nonatomic,strong) NSMutableArray<NSString *> *paths;
@property(nonatomic) NSInteger maximum;
@property(nonatomic) long long limit;
@property(nonatomic) BOOL saving;
@property(nonatomic) BOOL photos;
- (void)load:(NSArray<NSItemProvider *> *)providers at:(NSUInteger)index;
@end

@implementation CipherPicker
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController *)controller {
    self.result(nil,YES);
}

- (BOOL)append:(NSURL *)source title:(NSString *)title {
    if (!source.isFileURL || title.length==0 || title.length>255) return NO;
    const auto name=QString::fromNSString(title);
    const Attachment::Description item{QUuid::createUuid(),QUuid::createUuid(),0,name,"application/octet-stream"};
    if (!item.valid() || name=="." || name==".." || name.contains('/') || name.contains('\\') ||
        name.contains(QChar::Null) || name.toUtf8().size()>255) return NO;
    // 同名附件也使用不同目录，发送时保留用户看到的原文件名。
    const auto directory=QString::fromNSString(self.directory)+"/"+QString::number(self.paths.count);
    if (!QDir().mkdir(directory) || !Apple::protect(directory)) return NO;
    const auto path=directory+"/"+name;
    if (!importFile(source,path,self.limit)) return NO;
    [self.paths addObject:path.toNSString()];
    return YES;
}

- (void)documentPicker:(UIDocumentPickerViewController *)controller didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
    if (urls.count==0) { self.result(nil,YES); return; }
    if (self.saving) { self.result(@[],NO); return; }
    if (urls.count>self.maximum) { self.result(nil,NO); return; }
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0),^{
        for (NSURL *file in urls) {
            @autoreleasepool {
                BOOL access=[file startAccessingSecurityScopedResource];
                NSFileCoordinator *coordinator=[[NSFileCoordinator alloc] initWithFilePresenter:nil];
                __block BOOL copied=NO;
                NSError *error=nil;
                [coordinator coordinateReadingItemAtURL:file options:0 error:&error byAccessor:^(NSURL *url) {
                    copied=[self append:url title:file.lastPathComponent];
                }];
                if (access) [file stopAccessingSecurityScopedResource];
                if (!copied || error) { self.result(nil,NO); return; }
            }
        }
        self.result(self.paths,NO);
    });
}

- (void)picker:(PHPickerViewController *)picker didFinishPicking:(NSArray<PHPickerResult *> *)results {
    NSMutableArray<NSItemProvider *> *items=[NSMutableArray arrayWithCapacity:results.count];
    for (PHPickerResult *item in results) [items addObject:item.itemProvider];
    // 等系统相册退出后再打开确认面板，防止两个弹层同时呈现。
    [picker dismissViewControllerAnimated:YES completion:^{
        if (!items.count) { self.result(nil,YES); return; }
        [self load:items at:0];
    }];
}

- (void)load:(NSArray<NSItemProvider *> *)providers at:(NSUInteger)index {
    if (!providers.count || providers.count>self.maximum) { self.result(nil,NO); return; }
    if (index==providers.count) { self.result(self.paths,NO); return; }
    NSItemProvider *provider=providers[index];
    NSString *type=nil;
    if (self.photos) {
        if ([provider hasItemConformingToTypeIdentifier:UTTypePNG.identifier]) type=UTTypePNG.identifier;
        else if ([provider hasItemConformingToTypeIdentifier:UTTypeJPEG.identifier]) type=UTTypeJPEG.identifier;
        else if ([provider hasItemConformingToTypeIdentifier:UTTypeImage.identifier]) type=UTTypeImage.identifier;
    } else {
        // 拖放只接收系统提供的文件副本，不解引用来自外部应用的路径。
        for (NSString *identifier in provider.registeredTypeIdentifiers) {
            UTType *value=[UTType typeWithIdentifier:identifier];
            if ([value conformsToType:UTTypeData] && ![value conformsToType:UTTypeURL] &&
                ![value conformsToType:UTTypeDirectory]) { type=identifier; break; }
        }
    }
    if (!type) { self.result(nil,NO); return; }
    NSString *suggestion=provider.suggestedName.lastPathComponent;
    [provider loadFileRepresentationForTypeIdentifier:type completionHandler:^(NSURL *url,NSError *error) {
        if (error || !url.isFileURL) { self.result(nil,NO); return; }
        NSString *name=suggestion;
        NSString *suffix=url.pathExtension;
        if (!suffix.length) suffix=[UTType typeWithIdentifier:type].preferredFilenameExtension;
        if (self.photos) {
            name=name.stringByDeletingPathExtension;
            if (!name.length) name=[NSString stringWithFormat:@"Photo-%lu",(unsigned long)index+1];
        } else if (!name.length) name=url.lastPathComponent;
        if (!name.pathExtension.length && suffix.length) name=[name stringByAppendingPathExtension:suffix];
        if (![self append:url title:name]) { self.result(nil,NO); return; }
        dispatch_async(dispatch_get_main_queue(),^{ [self load:providers at:index+1]; });
    }];
}
@end

#ifdef CIPHERCHAT_SIMULATOR
// 仅模拟器将两份本地样例交给系统文件提供器。
bool Apple::sample(Phone *phone,const QString &dir) {
    if (!qEnvironmentVariableIsSet("CIPHERCHAT_CASE") || !phone) return false;
    NSMutableArray<NSItemProvider *> *items=[NSMutableArray array];
    for (const auto &name:{QStringLiteral("trail.txt"),QStringLiteral("lake.png")}) {
        NSURL *url=[NSURL fileURLWithPath:(dir+name).toNSString()];
        NSItemProvider *item=[[NSItemProvider alloc] initWithContentsOfURL:url];
        if (!item) return false;
        item.suggestedName=name.toNSString();
        [items addObject:item];
    }
    auto offer=std::make_shared<Apple::Drop>();
    offer->items=[items copy];
    phone->drop(offer);
    return true;
}
#endif

void Phone::drop(std::shared_ptr<Apple::Drop> offer) {
    if (!panel || guard.locked() || busy() || !offer || !offer->items.count || offer->items.count>20) return;
    supply=std::move(offer);
    choose("file");
    supply.reset();
}

void Phone::closePicker() {
    if (!dialog) return;
    const auto prior=std::move(dialog);
    prior->closed.store(true);
    dispatch_async(dispatch_get_main_queue(),^{ closeDialog(prior); });
}

void Phone::picker(const QString &mime,const QString &name) {
    const bool save=!name.isEmpty();
    const bool images=!save && mime=="image/*";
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
    const auto maximum=(task=="file" || task=="image") ? 20 : 1;
    const auto offer=supply;
    const auto picker=std::make_shared<Apple::Picker>();
    dialog=picker;
    dispatch_async(dispatch_get_main_queue(),^{
        if (picker->closed.load()) return;
        UIViewController *host=presenter();
        if (!host || !keep) {
            Apple::post([owner,token] {
                if (!owner || owner->revision!=token) return;
                owner->reset();
                emit owner->toast("请返回应用后重试");
            });
            return;
        }
        CipherPicker *delegate=[CipherPicker new];
        delegate.saving=save;
        delegate.directory=keep->path().toNSString();
        delegate.paths=[NSMutableArray array];
        delegate.limit=limit;
        delegate.maximum=maximum;
        delegate.result=^(NSArray<NSString *> *paths,BOOL cancelled) {
            QList<QUrl> items;
            for (NSString *location in paths) items.append(QUrl::fromLocalFile(QString::fromNSString(location)));
            const bool ok=paths && (save || !items.isEmpty());
            Apple::post([owner,token,items,save,ok,cancelled,keep,picker]{
                if (!owner || owner->revision!=token || owner->folder!=keep || owner->dialog!=picker) return;
                owner->dialog.reset();
                if (cancelled || owner->guard.locked()) return owner->reset();
                if (!save && ok) {
                    owner->path=items.first().toLocalFile();
                    owner->files=items;
                }
                owner->imported(ok,save);
            });
        };
        if (offer) { [delegate load:offer->items at:0]; return; }
        UIViewController *controller=nil;
        if (images) {
            delegate.photos=YES;
            PHPickerConfiguration *config=[PHPickerConfiguration new];
            config.selectionLimit=maximum;
            config.filter=PHPickerFilter.imagesFilter;
            config.preferredAssetRepresentationMode=PHPickerConfigurationAssetRepresentationModeCompatible;
            PHPickerViewController *photos=[[PHPickerViewController alloc] initWithConfiguration:config];
            photos.delegate=delegate;
            controller=photos;
        } else {
            UIDocumentPickerViewController *files=save ?
                [[UIDocumentPickerViewController alloc] initForExportingURLs:@[[NSURL fileURLWithPath:target.toNSString()]] asCopy:YES] :
                [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[UTTypeData] asCopy:NO];
            files.allowsMultipleSelection=!save && maximum>1;
            files.delegate=delegate;
            controller=files;
        }
        objc_setAssociatedObject(controller,@selector(picker:didFinishPicking:),delegate,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        if (picker->closed.load()) return;
        picker->controller=controller;
        [host presentViewController:controller animated:YES completion:^{
            if (picker->closed.load()) closeDialog(picker);
        }];
    });
    emit changed();
}
