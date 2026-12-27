import SwiftUI

struct Paper: UIViewRepresentable {
    let style: Int
    @Environment(\.colorScheme) private var scheme
    func makeUIView(context: Context) -> UIView {
        let view = UIView()
        view.isUserInteractionEnabled = false
        view.tag = -1
        return view
    }
    func updateUIView(_ view: UIView, context: Context) {
        let dark = scheme == .dark
        let key = style + (dark ? 10 : 0)
        guard view.tag != key else { return }
        view.tag = key
        if style == 0 { view.backgroundColor = .systemGroupedBackground; return }
        view.backgroundColor = UIColor(patternImage: Self.tile(style, dark))
    }
    private static let cache = NSCache<NSNumber, UIImage>()
    private static func tile(_ style: Int, _ dark: Bool) -> UIImage {
        let key = NSNumber(value: style + (dark ? 10 : 0))
        if let image = cache.object(forKey: key) { return image }
        let hue = style == 2 ? 0.076 : style == 3 ? 0.61 : 0.435
        let paper = UIColor(hue: hue, saturation: dark ? 0.26 : 0.052, brightness: dark ? 0.105 : 0.963, alpha: 1)
        let tint = UIColor(hue: hue, saturation: 0.5, brightness: dark ? 0.89 : 0.38, alpha: dark ? 0.1 : 0.085)
        let renderer = UIGraphicsImageRenderer(size: CGSize(width: 245, height: 274))
        let image = renderer.image { ctx in
            let c = ctx.cgContext
            c.setFillColor(paper.cgColor); c.fill(CGRect(x: 0, y: 0, width: 245, height: 274))
            c.setStrokeColor(tint.cgColor); c.setFillColor(tint.cgColor)
            c.setLineWidth(1.25); c.setLineCap(.round); c.setLineJoin(.round)
            func shape(_ points: [CGPoint]) {
                c.addLines(between: points); c.strokePath()
            }
            func star(_ x: CGFloat, _ y: CGFloat, _ r: CGFloat) {
                for i in 0..<4 {
                    let a = CGFloat(i) * .pi/2
                    c.move(to: .init(x: x+r*cos(a), y: y+r*sin(a)))
                    c.addQuadCurve(to: .init(x: x-r*sin(a), y: y+r*cos(a)), control: .init(x: x, y: y))
                    c.strokePath()
                }
            }
            func leaf(_ x: CGFloat, _ y: CGFloat) {
                c.move(to: CGPoint(x: x, y: y))
                c.addQuadCurve(to: CGPoint(x: x+22, y: y-22), control: CGPoint(x: x+25, y: y+4))
                c.addQuadCurve(to: CGPoint(x: x, y: y), control: CGPoint(x: x-5, y: y-23))
                c.strokePath()
                shape([CGPoint(x: x-4, y: y+4), CGPoint(x: x+13, y: y-13)])
            }
            star(36, 35, 9); star(142, 125, 8); star(204, 212, 12); star(70, 189, 6)
            leaf(73, 106); leaf(140, 252)
            shape([.init(x: 182, y: 54), .init(x: 196, y: 37), .init(x: 207, y: 54)])
            shape([.init(x: 201, y: 46), .init(x: 208, y: 39), .init(x: 219, y: 54), .init(x: 182, y: 54)])
            shape([.init(x: 191, y: 60), .init(x: 206, y: 60)])
            c.strokeEllipse(in: .init(x: 212, y: 29, width: 6, height: 6))
            c.strokeEllipse(in: .init(x: 112, y: 30, width: 9, height: 9))
            c.strokeEllipse(in: .init(x: 21, y: 142, width: 7, height: 7))
            for p in [CGPoint(x: 63, y: 56), .init(x: 136, y: 75), .init(x: 34, y: 96),
                      .init(x: 187, y: 101), .init(x: 159, y: 171), .init(x: 98, y: 220),
                      .init(x: 225, y: 252), .init(x: 16, y: 207), .init(x: 89, y: 148)] {
                c.fillEllipse(in: CGRect(origin: p, size: .init(width: 2.8, height: 2.8)))
            }
            shape([.init(x: 27, y: 239), .init(x: 62, y: 230), .init(x: 49, y: 258),
                   .init(x: 43, y: 245), .init(x: 27, y: 239)])
            shape([.init(x: 43, y: 245), .init(x: 62, y: 230)])
            for offset: CGFloat in [0, 6] {
                c.move(to: .init(x: 198, y: 145+offset))
                c.addCurve(to: .init(x: 226, y: 145+offset), control1: .init(x: 207, y: 132+offset),
                           control2: .init(x: 218, y: 158+offset))
                c.strokePath()
            }
        }
        cache.setObject(image, forKey: key)
        return image
    }
}
