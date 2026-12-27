#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN
@interface CCCore : NSObject
+ (void)start:(void (^)(NSDictionary<NSString *, id> *snapshot))receive;
+ (void)drop:(NSArray<NSItemProvider *> *)items key:(NSString *)key epoch:(NSInteger)epoch;
+ (void)send:(NSDictionary<NSString *, id> *)command;
@end
NS_ASSUME_NONNULL_END
