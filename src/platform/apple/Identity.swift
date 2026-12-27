import SwiftUI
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

struct Avatar: View {
    @Environment(Client.self) private var client
    var key: String
    var name: String
    var glyph = ""
    var faces: [Fields] = []
    var size: CGFloat = 48
    @State private var photo: UIImage?
    @State private var token = ""
    private var source: String { client.photos.str(key) }

    var body: some View {
        Group {
            if let photo, token == source {
                Image(uiImage: photo).resizable().scaledToFill()
            } else if faces.count > 1 && glyph.isEmpty {
                ZStack {
                    Circle().fill(Color.jade.opacity(0.12))
                    let count = min(faces.count, 4)
                    ForEach(0..<count, id: \.self) { i in
                        let person = faces[i]
                        Tile(key: person.str("account"), name: person.str("name"), glyph: person.str("avatar"),
                             size: size * (count == 2 ? 0.60 : 0.48))
                            .overlay(Circle().stroke(.background, lineWidth: size * 0.026))
                            .offset(position(i, count))
                    }
                }
            } else {
                Tile(key: key, name: name, glyph: glyph, size: size)
            }
        }
        .frame(width: size, height: size).clipShape(Circle())
        .accessibilityHidden(true)
        .onChange(of: source, initial: true) { _, src in
            token = src
            photo = nil
            if !src.isEmpty {
                Pictures.shared.load(src, name: key) { image in
                    if token == src { photo = image }
                }
            }
        }
    }

    private func position(_ i: Int, _ count: Int) -> CGSize {
        if count == 2 {
            let d = size * (i == 0 ? -0.14 : 0.14)
            return CGSize(width: d, height: d)
        }
        if count == 3 && i == 0 { return CGSize(width: 0, height: -size * 0.19) }
        let dx: CGFloat = (i + count).isMultiple(of: 2) ? -0.20 : 0.20
        let dy: CGFloat = count == 3 || i >= 2 ? 0.19 : -0.19
        return CGSize(width: size * dx, height: size * dy)
    }
}

enum Palette {
    private static let hues: [Double] = [0.456, 0.57, 0.08, 0.64, 0.95, 0.515, 0.77, 0.384]
    static func hue(_ key: String) -> Double {
        let id = key.hasPrefix("p/") ? key.dropFirst(2) : key[...]
        return hues[id.utf8.reduce(0) { ($0 &* 31 &+ Int($1)) & 0xffff } % hues.count]
    }
}

private struct Tile: View {
    var key: String
    var name: String
    var glyph: String
    var size: CGFloat
    private var hue: Double { Palette.hue(key) }
    var body: some View {
        ZStack {
            Circle().fill(LinearGradient(colors: [
                Color(hue: hue, saturation: 0.51, brightness: 0.78),
                Color(hue: hue + 0.012, saturation: 0.72, brightness: 0.55)
            ], startPoint: .topLeading, endPoint: .bottomTrailing))
            Text(glyph.isEmpty ? String(name.prefix(1)).uppercased() : glyph)
                .font(.system(size: size * 0.42, weight: .semibold, design: .rounded))
                .foregroundStyle(.white).lineLimit(1).minimumScaleFactor(0.5)
                .frame(width: size * 0.8)
        }.frame(width: size, height: size)
    }
}

struct Receipt: View {
    let mark: String
    var body: some View {
        Group {
            switch mark {
            case "saved", "double", "read":
                ZStack {
                    Image(systemName: "checkmark").offset(x: mark == "saved" ? 0 : -2.7)
                    if mark != "saved" {
                        Image(systemName: "checkmark").offset(x: 2.7)
                    }
                }
                .foregroundStyle(mark == "read" ? Color.blue : .secondary)
                .accessibilityLabel(mark == "saved" ? "服务器已确认" : mark == "read" ? "对方已读" : "对方设备已解密")
            case "sending":
                Image(systemName: "clock").accessibilityLabel("发送中")
            case "expired":
                Image(systemName: "clock.badge.exclamationmark").accessibilityLabel("已过期")
            case "unknown":
                Image(systemName: "questionmark.circle").foregroundStyle(.orange).accessibilityLabel("等待确认")
            case "":
                EmptyView()
            default:
                Image(systemName: "exclamationmark.circle").foregroundStyle(.red).accessibilityLabel("发送失败")
            }
        }.font(.caption2.bold()).frame(minWidth: 16)
    }
}
