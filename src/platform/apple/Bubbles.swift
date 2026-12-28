import UIKit

// 只保留尺寸和样式，不把正文或图片存入排版缓存。
@MainActor
final class Geometry {
    private final class Entry {
        let value: Metrics
        init(_ value: Metrics) { self.value = value }
    }
    private var fonts: Lettering?
    private let cache = NSCache<NSNumber, Entry>()
    init() { cache.countLimit = 640 }
    func clear() { cache.removeAllObjects(); fonts = nil }

    func size(_ line: Line, width: CGFloat, traits: UITraitCollection, group: Bool, words: Bool = false) -> Metrics {
        var code = Hasher()
        code.combine(width)
        code.combine(traits.preferredContentSizeCategory.rawValue)
        code.combine(traits.legibilityWeight == .bold)
        code.combine(group)
        code.combine(line.own)
        code.combine(line.first)
        code.combine(line.last)
        code.combine(line.boundary)
        code.combine(line.divider)
        code.combine(line.text)
        code.combine(line.citation)
        code.combine(line.time)
        code.combine(line.attachment)
        code.combine(!line.source.isEmpty && line.photo)
        code.combine(line.aspect)
        if group && line.first && !line.own { code.combine(line.name) }
        code.combine(words)
        if words && line.own { code.combine(line.mark) }
        switch line.mark {
        case "invalid", "failed", "expired", "unknown": code.combine(line.mark)
        default: break
        }
        let key = NSNumber(value: code.finalize())
        if let saved = cache.object(forKey: key) {
#if targetEnvironment(simulator)
            Probe.measured(hit: true)
#endif
            return saved.value
        }
#if targetEnvironment(simulator)
        Probe.measured(hit: false)
#endif
        let type: Lettering
        if let fonts, fonts.fits(traits) {
            type = fonts
        } else {
            type = Lettering(traits)
            fonts = type
        }
        let value = Metrics(line, width: width, traits: traits, group: group, words: words, fonts: type)
        cache.setObject(Entry(value), forKey: key)
        return value
    }
}

// 同一页的消息共享系统字体，字号或粗体变化时重新取得。
final class Lettering {
    private struct Stamp: Hashable {
        let text: String
        let width: CGFloat
    }
    private var stamps = [Stamp: CGSize]()
    let body: UIFont
    let small: UIFont
    let meta: UIFont
    private let category: UIContentSizeCategory
    private let bold: Bool

    init(_ traits: UITraitCollection) {
        category = traits.preferredContentSizeCategory
        bold = traits.legibilityWeight == .bold
        body = UIFont.preferredFont(forTextStyle: .body, compatibleWith: traits)
        small = UIFont.preferredFont(forTextStyle: .footnote, compatibleWith: traits)
        meta = UIFont.preferredFont(forTextStyle: .caption2, compatibleWith: traits)
    }

    // 同一分钟的时间和回执只排一次，不保存正文。
    func stamp(_ text: String, _ width: CGFloat, _ calculate: () -> CGSize) -> CGSize {
        let key = Stamp(text: text, width: width)
        if let size = stamps[key] { return size }
        let size = calculate()
        if stamps.count >= 64 { stamps.removeAll(keepingCapacity: true) }
        stamps[key] = size
        return size
    }

    func fits(_ traits: UITraitCollection) -> Bool {
        category == traits.preferredContentSizeCategory && bold == (traits.legibilityWeight == .bold)
    }
}

struct Metrics {
    var bubble = CGRect.zero
    var date = CGRect.zero
    var boundary = CGRect.zero
    var sender = CGRect.zero
    var avatar = CGRect.zero
    var quote = CGRect.zero
    var photo = CGRect.zero
    var file = CGRect.zero
    var text = CGRect.zero
    var info = CGRect.zero
    var receipt = CGRect.zero
    var height: CGFloat = 0
    let font: UIFont
    let small: UIFont
    let meta: UIFont
    let label: String

    init(_ line: Line, width: CGFloat, traits: UITraitCollection, group: Bool, words: Bool = false,
         fonts: Lettering? = nil) {
        let type = fonts ?? Lettering(traits)
        font = type.body
        small = type.small
        meta = type.meta
        switch line.mark {
        case "invalid": label = "已失效 · " + line.time
        case "failed": label = "发送失败 · " + line.time
        case "expired": label = "已过期 · " + line.time
        case "unknown": label = "待确认 · " + line.time
        default:
            let status = words && line.own ? Palette.status(line.mark) : ""
            label = status.isEmpty ? line.time : [status, line.time].filter { !$0.isEmpty }.joined(separator: " · ")
        }
        let leading = group && !line.own
        let side = max(12, (width - 850) / 2)
        let inset: CGFloat = 12
        let avail = max(80, width - side * 2 - (leading ? 40 : 0) - 24)
        let maxWidth = min(avail, max(110, min(560, width * (traits.preferredContentSizeCategory.isAccessibilityCategory ? 0.9 : 0.79))))
        let cap = maxWidth - inset * 2
        let top: CGFloat = line.first ? 8 : 2.5
        var y = top
        func size(_ text: String, _ f: UIFont, _ bound: CGFloat) -> CGSize {
            let box = (text as NSString).boundingRect(with: CGSize(width: bound, height: .greatestFiniteMagnitude),
                                options: [.usesLineFragmentOrigin, .usesFontLeading], attributes: [.font: f], context: nil)
            return CGSize(width: min(bound, ceil(box.width)+1.5), height: ceil(max(box.height, f.lineHeight)) + 1)
        }
        if !line.divider.isEmpty {
            let field = size(line.divider, small, cap)
            date = CGRect(x: (width - field.width)/2 - 10, y: y+4, width: field.width+20, height: field.height+7)
            y = date.maxY+10
        }
        if line.boundary {
            boundary = CGRect(x: 0, y: y+2, width: width, height: small.lineHeight+12)
            y = boundary.maxY+6
        }
        let checks: CGFloat = line.own ? 22 : 0
        let bound = max(1, cap-checks)
        let stamp = type.stamp(label, bound) { size(label, meta, bound) }
        let total = min(cap, stamp.width+checks)
        let preview = !line.source.isEmpty && line.photo
        let fileWidth: CGFloat = line.attachment && !preview ? 46 : 0
        let message = size(line.text, font, max(20, cap - fileWidth))
        let short = message.height < font.lineHeight * 1.5 && !line.attachment
        let inline = short && stamp.height < meta.lineHeight * 1.5 && message.width + total + 10 <= cap
        let name = leading && line.first ? size(line.name, small, cap).width : 0
        let fileLength = line.attachment ? min(cap, max(156, message.width + fileWidth)) : message.width
        let body = preview ? min(cap, min(248, max(150, 192 * line.aspect))) : fileLength
        let citation = line.citation.isEmpty ? 0 : min(cap, size(line.citation, small, cap).width+16)
        let content = min(cap, max(body + (inline ? total+10 : 0), max(name, max(total, citation))))
        let length = content+inset*2
        let x = line.own ? width-side-length : side+(leading ? 40 : 0)
        var offset: CGFloat = 8
        if name > 0 {
            sender = CGRect(x: inset, y: offset, width: content, height: ceil(small.lineHeight)+2)
            offset = sender.maxY+3
        }
        if !line.citation.isEmpty {
            let quoteHeight = size(line.citation, small, max(content-16, 1)).height
            quote = CGRect(x: 6, y: offset-1, width: length-12, height: min(quoteHeight, ceil(2*small.lineHeight)+2)+12)
            offset = quote.maxY+5
        }
        if preview {
            let height = min(256, max(80, (length - 10) / line.aspect))
            photo = CGRect(x: 5, y: offset-3, width: length-10, height: height)
            offset = photo.maxY+4
        } else if line.attachment {
            file = CGRect(x: inset, y: offset+2, width: 38, height: 38)
            text = CGRect(x: file.maxX+8, y: offset, width: max(0, content-46),
                          height: min(message.height, ceil(2*font.lineHeight)+2))
            offset = max(file.maxY, text.maxY+small.lineHeight+2)+3
        } else {
            text = CGRect(x: inset, y: offset, width: inline ? max(1,content - total-8) : content,
                          height: message.height)
            offset = text.maxY
        }
        let last = max(ceil(meta.lineHeight)+2, stamp.height+1)
        let infoY = inline ? max(7,offset-last+1) : offset+2
        info = CGRect(x: length-inset-total, y: infoY, width: max(0,total-checks), height: last)
        if line.own {
            receipt = CGRect(x: length-inset-18, y: infoY+(last-16)/2, width: 18, height: 16)
        }
        bubble = CGRect(x: x, y: y, width: length, height: ceil(max(offset,info.maxY))+7)
        if leading && line.last { avatar = CGRect(x: side, y: bubble.maxY-32, width: 32, height: 32) }
        height = ceil(bubble.maxY+1)
    }
}

final class Checks: UIView {
    var mark = "" { didSet { setNeedsDisplay() } }
    override init(frame: CGRect) {
        super.init(frame: frame)
        isOpaque = false
        contentMode = .redraw
        isUserInteractionEnabled = false
        registerForTraitChanges([UITraitUserInterfaceStyle.self, UITraitAccessibilityContrast.self]) { (view: Checks, _) in
            view.setNeedsDisplay()
        }
    }
    required init?(coder: NSCoder) { fatalError() }
    override func draw(_ rect: CGRect) {
        if ["saved","double","read"].contains(mark) {
            (mark == "read" ? UIColor.receipt : UIColor.stamp).setStroke()
            let path = UIBezierPath()
            path.lineWidth = 1.5
            path.lineCapStyle = .round
            path.lineJoinStyle = .round
            let start: CGFloat = mark == "saved" ? 3 : 0.8
            path.move(to: CGPoint(x: start, y: 8.5))
            path.addLine(to: CGPoint(x: start+3.4, y: 12))
            path.addLine(to: CGPoint(x: start+10.3, y: 4.3))
            if mark != "saved" {
                path.move(to: CGPoint(x: 7.5, y: 10))
                path.addLine(to: CGPoint(x: 9.5, y: 12))
                path.addLine(to: CGPoint(x: 16.4, y: 4.3))
            }
            path.stroke()
        } else {
            let name = mark == "sending" ? "clock" : mark == "unknown" ? "questionmark.circle" : "exclamationmark.circle"
            let color: UIColor = mark == "sending" ? .stamp : mark == "unknown" ? .systemOrange : .systemRed
            UIImage(systemName: name)?.withTintColor(color, renderingMode: .alwaysOriginal)
                .draw(in: CGRect(x: 3, y: 1.5, width: 13, height: 13))
        }
    }
}

final class Bubble: UICollectionViewCell, UIGestureRecognizerDelegate, UIContextMenuInteractionDelegate {
    let bubble = UIView()
    let body = UILabel()
    private var date: UILabel?
    private var boundary: UILabel?
    private var sender: UILabel?
    private var avatar: UILabel?
    private var quote: UILabel?
    private var strip: UIView?
    private var preview: UIImageView?
    private var file: UIImageView?
    private var size: UILabel?
    private let info = UILabel()
    private var receipt: Checks?
    private var links: UITextView?
    private var shown = ""
    private lazy var corners = CAShapeLayer()
    private var shape = -1
    private var reply: (() -> Void)?
    private var ready = false
    private lazy var feedback = UISelectionFeedbackGenerator()
    var id = ""
    var actions: ((String) -> UIContextMenuConfiguration?)?
    var activate: ((String) -> Bool)?
    override var accessibilityActivationPoint: CGPoint {
        get {
            guard !id.isEmpty, !bubble.bounds.isEmpty, window != nil else { return super.accessibilityActivationPoint }
            let frame = UIAccessibility.convertToScreenCoordinates(bubble.bounds, in: bubble)
            return CGPoint(x: frame.midX, y: frame.midY)
        }
        set { super.accessibilityActivationPoint = newValue }
    }

    override func accessibilityActivate() -> Bool {
        guard !id.isEmpty, let activate else { return super.accessibilityActivate() }
        return activate(id)
    }
    private lazy var swipe = UIPanGestureRecognizer(target: self, action: #selector(pan))

    override init(frame: CGRect) {
        super.init(frame: frame)
#if targetEnvironment(simulator)
        Probe.cell(created: true)
#endif
        contentView.addSubview(bubble)
        bubble.addSubview(body)
        bubble.addSubview(info)
        body.lineBreakMode = .byWordWrapping
        info.textColor = .stamp
        info.textAlignment = .right
        info.numberOfLines = 0
        info.lineBreakMode = .byWordWrapping
        if #unavailable(iOS 26.0) { bubble.layer.mask = corners }
        swipe.delegate = self
        swipe.maximumNumberOfTouches = 1
        bubble.addGestureRecognizer(swipe)
        bubble.addInteraction(UIContextMenuInteraction(delegate: self))
        isAccessibilityElement = true
    }
    required init?(coder: NSCoder) { fatalError() }

    override func prepareForReuse() {
        super.prepareForReuse()
        id = ""
        reply = nil
        actions = nil
        activate = nil
        accessibilityHint = nil
        ready = false
        shown = ""
        preview?.image = nil
        body.text = nil
        info.text = nil
        links?.text = nil
        accessibilityLabel = nil
        accessibilityCustomActions = nil
        for label in [date, boundary, sender, avatar, quote, size] {
            label?.text = nil
            label?.isHidden = true
        }
        strip?.isHidden = true
        receipt?.isHidden = true
        preview?.isHidden = true
        file?.isHidden = true
        bubble.transform = .identity
        bubble.layer.removeAllAnimations()
    }

    func show(_ line: Line, layout m: Metrics, respond: (() -> Void)?) {
#if targetEnvironment(simulator)
        Probe.cell(created: false)
#endif
        id = line.id
        reply = respond
        swipe.isEnabled = respond != nil
        // 普通文字消息只创建正文和时间，其他控件在首次显示时加入。
        if let view = label(&date, in: contentView, frame: m.date, style: {
            $0.textAlignment = .center
            $0.backgroundColor = .secondarySystemGroupedBackground.withAlphaComponent(0.85)
            $0.textColor = .stamp
            $0.layer.masksToBounds = true
        }) {
            view.text = line.divider
            view.font = m.small
            view.layer.cornerRadius = m.date.height / 2
        }
        if let view = label(&boundary, in: contentView, frame: m.boundary, style: {
            $0.textAlignment = .center
            $0.textColor = .ink
            $0.backgroundColor = UIColor.incoming.withAlphaComponent(0.78)
        }) {
            view.text = "未读消息"
            view.font = m.small
        }
        if let view = label(&avatar, in: contentView, frame: m.avatar, style: {
            $0.textAlignment = .center
            $0.layer.cornerRadius = 16
            $0.layer.masksToBounds = true
            $0.font = .systemFont(ofSize: 16, weight: .semibold)
            $0.textColor = .white
        }) {
            view.text = line.avatar.isEmpty ? String(line.name.prefix(1)).uppercased() : line.avatar
            view.backgroundColor = UIColor(hue: CGFloat(Palette.hue(line.author)), saturation: 0.6, brightness: 0.66, alpha: 1)
        }
        bubble.frame = m.bubble
        bubble.backgroundColor = line.own ? .outgoing : .incoming
        path(line)
        if let view = label(&sender, in: bubble, frame: m.sender, style: { $0.textColor = .ink }) {
            view.text = line.name
            view.font = m.small
        }
        if let view = label(&quote, in: bubble, frame: m.quote, style: {
            $0.numberOfLines = 2
            $0.textColor = .ink
            $0.backgroundColor = UIColor.ink.withAlphaComponent(0.10)
            $0.layer.cornerRadius = 8
            $0.layer.masksToBounds = true
        }) {
            view.font = m.small
            view.text = "   " + line.citation
            if strip == nil {
                let mark = UIView()
                mark.backgroundColor = .ink
                mark.layer.cornerRadius = 1.5
                bubble.addSubview(mark)
                strip = mark
            }
            strip?.isHidden = false
            strip?.frame = CGRect(x: m.quote.minX+1, y: m.quote.minY+3, width: 3, height: m.quote.height-6)
        } else {
            strip?.isHidden = true
        }
        body.text = line.text; body.font = m.font; body.frame = m.text
        body.numberOfLines = line.attachment ? 2 : 0
        body.lineBreakMode = line.attachment ? .byTruncatingMiddle : .byWordWrapping
        let link = !line.attachment && (line.text.contains("://") || line.text.contains("www."))
        if link {
            let view = links ?? makeLinks()
            view.frame = m.text
            view.font = m.font
            view.text = line.text
            view.textColor = .label
        }
        if !link { links?.text = nil }
        links?.isHidden = !link
        body.isHidden = link || m.text.isEmpty
        if !m.file.isEmpty {
            if file == nil {
                let icon = UIImageView()
                icon.tintColor = .ink
                icon.contentMode = .scaleAspectFit
                bubble.addSubview(icon)
                file = icon
            }
            file?.isHidden = false
            file?.frame = m.file
            file?.image = UIImage(systemName: line.photo ? "photo" : "doc.fill")
            let rect = CGRect(x: m.text.minX, y: m.text.maxY+1, width: m.text.width, height: m.small.lineHeight+1)
            let amount = label(&size, in: bubble, frame: rect) { $0.textColor = .stamp }
            amount?.font = m.small
            amount?.text = ByteCountFormatter.string(fromByteCount: Int64(line.bytes), countStyle: .file)
        } else {
            file?.isHidden = true
            size?.text = nil
            size?.isHidden = true
        }
        if !m.photo.isEmpty {
            if preview == nil {
                let picture = UIImageView()
                picture.contentMode = .scaleAspectFit
                picture.backgroundColor = .tertiarySystemFill
                picture.clipsToBounds = true
                picture.layer.cornerRadius = 12
                bubble.addSubview(picture)
                preview = picture
            }
            preview?.frame = m.photo
            preview?.isHidden = false
            if shown != line.source {
                preview?.image = nil
                shown = line.source
                Pictures.shared.load(shown, name: line.id) { [weak self, id = line.id, source = line.source] image in
                    if self?.id == id && self?.shown == source { self?.preview?.image = image }
                }
            }
        } else {
            shown = ""
            preview?.isHidden = true
            preview?.image = nil
        }
        info.frame = m.info; info.text = m.label; info.font = m.meta
        if line.own && !line.mark.isEmpty {
            if receipt == nil {
                let checks = Checks()
                bubble.addSubview(checks)
                receipt = checks
            }
            receipt?.frame = m.receipt
            receipt?.mark = line.mark
            receipt?.isHidden = false
#if targetEnvironment(simulator)
            if line.mark == "read" { Probe.contrast(info) }
#endif
        } else {
            receipt?.isHidden = true
        }
        accessibilityLabel = [line.own ? "我" : line.name, line.citation, line.text, line.time, line.status]
            .filter { !$0.isEmpty }.joined(separator: "，")
        accessibilityIdentifier = "message." + (line.own ? "sent" : "received")
        accessibilityHint = line.attachment ? (line.photo ? "双击预览图片" : "双击选择保存位置") : nil
        if !line.attachment { activate = nil }
    }

    func contextMenuInteraction(_ interaction: UIContextMenuInteraction,
                                configurationForMenuAtLocation point: CGPoint) -> UIContextMenuConfiguration? {
        guard !id.isEmpty, bubble.bounds.contains(point) else { return nil }
        return actions?(id)
    }

    func containsQuote(_ point: CGPoint) -> Bool {
        guard let quote, !quote.isHidden else { return false }
        return quote.frame.contains(convert(point, to: bubble))
    }

    private func label(_ stored: inout UILabel?, in parent: UIView, frame: CGRect,
                       style: (UILabel) -> Void) -> UILabel? {
        guard !frame.isEmpty else {
            stored?.isHidden = true
            stored?.text = nil
            return nil
        }
        let view = stored ?? UILabel()
        if stored == nil {
            style(view)
            parent.addSubview(view)
            stored = view
        }
        view.frame = frame
        view.isHidden = false
        return view
    }

    private func makeLinks() -> UITextView {
        let view = UITextView()
        view.backgroundColor = .clear
        view.isEditable = false
        view.isScrollEnabled = false
        view.dataDetectorTypes = [.link]
        view.textContainerInset = .zero
        view.textContainer.lineFragmentPadding = 0
        view.adjustsFontForContentSizeCategory = true
        bubble.addSubview(view)
        links = view
        return view
    }

    private func path(_ line: Line) {
        let bounds = bubble.bounds
        let a: CGFloat = !line.own && !line.first ? 6 : 18
        let b: CGFloat = line.own && !line.first ? 6 : 18
        let c: CGFloat = line.own ? (line.last ? 11 : 6) : 18
        let d: CGFloat = !line.own ? (line.last ? 11 : 6) : 18
        let key = (line.own ? 4 : 0) + (line.first ? 2 : 0) + (line.last ? 1 : 0)
        if #available(iOS 26.0, *) {
            guard shape != key else { return }
            shape = key
            bubble.cornerConfiguration = .corners(topLeftRadius: .fixed(Double(a)), topRightRadius: .fixed(Double(b)),
                                                   bottomLeftRadius: .fixed(Double(d)), bottomRightRadius: .fixed(Double(c)))
            return
        }
        guard shape != key || corners.frame != bounds else { return }
        shape = key
        let w = bounds.width, h = bounds.height
        let path = UIBezierPath()
        path.move(to: CGPoint(x: a, y: 0))
        path.addLine(to: CGPoint(x: w-b, y: 0))
        path.addQuadCurve(to: CGPoint(x: w, y: b), controlPoint: CGPoint(x: w, y: 0))
        path.addLine(to: CGPoint(x: w, y: h-c))
        path.addQuadCurve(to: CGPoint(x: w-c, y: h), controlPoint: CGPoint(x: w, y: h))
        path.addLine(to: CGPoint(x: d, y: h))
        path.addQuadCurve(to: CGPoint(x: 0, y: h-d), controlPoint: CGPoint(x: 0, y: h))
        path.addLine(to: CGPoint(x: 0, y: a))
        path.addQuadCurve(to: CGPoint(x: a, y: 0), controlPoint: .zero)
        path.close()
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        corners.frame = bounds
        corners.path = path.cgPath
        CATransaction.commit()
    }

    override func gestureRecognizerShouldBegin(_ gesture: UIGestureRecognizer) -> Bool {
        if gesture !== swipe { return super.gestureRecognizerShouldBegin(gesture) }
        let v = swipe.velocity(in: self)
        let point = swipe.location(in: self)
        return reply != nil && point.x > 26 && v.x > abs(v.y) * 1.6
    }
    @objc private func pan() {
        let dx = max(0, swipe.translation(in: self).x)
        if swipe.state == .began { feedback.prepare() }
        if swipe.state == .changed {
            bubble.transform = CGAffineTransform(translationX: min(72, dx * 0.76), y: 0)
            if dx > 64 && !ready { feedback.selectionChanged() }
            ready = dx > 64
        } else if [.ended, .cancelled, .failed].contains(swipe.state) {
            if swipe.state == .ended && ready { reply?() }
            ready = false
            UIView.animate(withDuration: UIAccessibility.isReduceMotionEnabled ? 0 : 0.22,
                           delay: 0, options: [.allowUserInteraction, .beginFromCurrentState]) {
                self.bubble.transform = .identity
            }
        }
    }
}
