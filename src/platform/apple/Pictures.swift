import UIKit
import ImageIO

final class Pictures: @unchecked Sendable {
    static let shared = Pictures()
    private let cache = NSCache<NSString, UIImage>()
    private let work = DispatchQueue(label: "CipherChat.Images", qos: .userInitiated)

    private init() {
        cache.totalCostLimit = 24 * 1024 * 1024
        cache.countLimit = 180
    }

    func clear() {
        work.async { [self] in cache.removeAllObjects() }
    }

    func load(_ source: String, name: String, pixels: Int = 248,
              receive: @escaping @MainActor (UIImage?) -> Void) {
        let key = "\(name):\(source.hashValue):\(pixels)" as NSString
        work.async { [self] in
            let output: UIImage? = autoreleasepool {
                if let found = cache.object(forKey: key) { return found }
                guard source.hasPrefix("data:image/png;base64,"), source.utf8.count <= 180_000,
                      let data = Data(base64Encoded: String(source.dropFirst(22))),
                      let image = Self.decode(data: data, pixels: pixels) else { return nil }
                cache.setObject(image, forKey: key, cost: Int(image.size.width * image.size.height * 4))
                return image
            }
            DispatchQueue.main.async { receive(output) }
        }
    }

    static func decode(data: Data, pixels: Int) -> UIImage? {
        guard let src = CGImageSourceCreateWithData(data as CFData, nil),
              CGImageSourceGetCount(src) == 1,
              let info = CGImageSourceCopyPropertiesAtIndex(src, 0, nil) as? [CFString: Any],
              let w = info[kCGImagePropertyPixelWidth] as? Int,
              let h = info[kCGImagePropertyPixelHeight] as? Int,
              (1...8192).contains(w), (1...8192).contains(h), w * h <= 20_000_000 else { return nil }
        let options: [CFString: Any] = [
            kCGImageSourceCreateThumbnailFromImageAlways: true,
            kCGImageSourceCreateThumbnailWithTransform: true,
            kCGImageSourceThumbnailMaxPixelSize: pixels,
            kCGImageSourceShouldCacheImmediately: true
        ]
        guard let cg = CGImageSourceCreateThumbnailAtIndex(src, 0, options as CFDictionary),
              CGImageSourceGetStatusAtIndex(src, 0) == .statusComplete else { return nil }
        return UIImage(cgImage: cg)
    }
}
