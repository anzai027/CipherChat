import SwiftUI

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
    @Environment(\.accessibilityDifferentiateWithoutColor) private var words
    let mark: String
    var body: some View {
        Group {
            switch mark {
            case "saved", "double", "read":
                HStack(spacing: 4) {
                    if words { Text(Palette.status(mark)).fixedSize() }
                    ZStack {
                        Image(systemName: "checkmark").offset(x: mark == "saved" ? 0 : -2.7)
                        if mark != "saved" {
                            Image(systemName: "checkmark").offset(x: 2.7)
                        }
                    }.frame(width: 18)
                }
                .accessibilityElement(children: .ignore)
                .foregroundStyle(Color(uiColor: mark == "read" ? .receipt : .stamp))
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
