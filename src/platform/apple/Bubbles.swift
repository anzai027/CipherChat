import UIKit

// 只保留尺寸和样式，不把正文或图片存入排版缓存。
@MainActor
final class Geometry {
    private final class Entry {
        let value: Metrics
        init(_ value: Metrics) { self.value = value }
    }
    private let cache = NSCache<NSNumber, Entry>()
    init() { cache.countLimit = 640 }
    func clear() { cache.removeAllObjects() }

    func size(_ line: Line, width: CGFloat, traits: UITraitCollection, group: Bool) -> Metrics {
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
        let value = Metrics(line, width: width, traits: traits, group: group)
        cache.setObject(Entry(value), forKey: key)
        return value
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

    init(_ line: Line, width: CGFloat, traits: UITraitCollection, group: Bool) {
        font = UIFont.preferredFont(forTextStyle: .body, compatibleWith: traits)
        small = UIFont.preferredFont(forTextStyle: .footnote, compatibleWith: traits)
        meta = UIFont.preferredFont(forTextStyle: .caption2, compatibleWith: traits)
        switch line.mark {
        case "invalid": label = "已失效 · " + line.time
        case "failed": label = "发送失败 · " + line.time
        case "expired": label = "已过期 · " + line.time
        case "unknown": label = "待确认 · " + line.time
        default: label = line.time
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
        let infoWidth = size(label, meta, cap).width
        let checks: CGFloat = line.own ? 22 : 0
        let total = min(cap, infoWidth+checks)
        let preview = !line.source.isEmpty && line.photo
        let fileWidth: CGFloat = line.attachment && !preview ? 46 : 0
        let message = size(line.text, font, max(20, cap - fileWidth))
        let short = message.height < font.lineHeight * 1.5 && !line.attachment
        let inline = short && message.width + total + 10 <= cap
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
        let last = ceil(meta.lineHeight)+2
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
    }
    required init?(coder: NSCoder) { fatalError() }
    override func draw(_ rect: CGRect) {
        if ["saved","double","read"].contains(mark) {
            (mark == "read" ? UIColor.systemBlue : UIColor.secondaryLabel).setStroke()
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
            let color: UIColor = mark == "sending" ? .secondaryLabel : mark == "unknown" ? .systemOrange : .systemRed
            UIImage(systemName: name)?.withTintColor(color, renderingMode: .alwaysOriginal)
                .draw(in: CGRect(x: 3, y: 1.5, width: 13, height: 13))
        }
    }
}

final class Bubble: UICollectionViewCell, UIGestureRecognizerDelegate, UIContextMenuInteractionDelegate {
    let bubble = UIView()
    let body = UILabel()
    private let date = UILabel()
    private let boundary = UILabel()
    private let sender = UILabel()
    private let avatar = UILabel()
    private let quote = UILabel()
    private let strip = UIView()
    private let preview = UIImageView()
    private let file = UIImageView()
    private let size = UILabel()
    private let info = UILabel()
    private let receipt = Checks()
    private var links: UITextView?
    private var shown = ""
    private let corners = CAShapeLayer()
    private var reply: (() -> Void)?
    private var ready = false
    private let feedback = UISelectionFeedbackGenerator()
    var id = ""
    var actions: ((String) -> UIContextMenuConfiguration?)?
    private lazy var swipe = UIPanGestureRecognizer(target: self, action: #selector(pan))

    override init(frame: CGRect) {
        super.init(frame: frame)
        for v in [date, boundary, avatar, bubble] { contentView.addSubview(v) }
        for v in [body, quote, strip, preview, file, size, info, receipt, sender] { bubble.addSubview(v) }
        date.textAlignment = .center
        date.backgroundColor = .secondarySystemGroupedBackground.withAlphaComponent(0.85)
        date.textColor = .secondaryLabel
        date.layer.masksToBounds = true
        boundary.text = "未读消息"
        boundary.textAlignment = .center
        boundary.textColor = .ink
        boundary.backgroundColor = UIColor.incoming.withAlphaComponent(0.78)
        avatar.textAlignment = .center
        avatar.layer.cornerRadius = 16
        avatar.layer.masksToBounds = true
        avatar.font = .systemFont(ofSize: 16, weight: .semibold)
        avatar.textColor = .white
        sender.textColor = .ink
        body.lineBreakMode = .byWordWrapping
        quote.numberOfLines = 2
        quote.textColor = .ink
        quote.backgroundColor = UIColor.ink.withAlphaComponent(0.10)
        quote.layer.cornerRadius = 8
        quote.layer.masksToBounds = true
        strip.backgroundColor = .ink
        strip.layer.cornerRadius = 1.5
        preview.contentMode = .scaleAspectFit
        preview.backgroundColor = UIColor.tertiarySystemFill
        preview.clipsToBounds = true
        preview.layer.cornerRadius = 12
        file.tintColor = .ink
        file.contentMode = .scaleAspectFit
        size.textColor = .secondaryLabel
        info.textColor = .secondaryLabel
        info.textAlignment = .right
        info.adjustsFontSizeToFitWidth = true
        bubble.layer.mask = corners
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
        ready = false
        shown = ""
        preview.image = nil
        links?.text = nil
        bubble.transform = .identity
        bubble.layer.removeAllAnimations()
    }

    func show(_ line: Line, layout m: Metrics, respond: (() -> Void)?) {
        id = line.id
        reply = respond
        swipe.isEnabled = respond != nil
        date.frame = m.date; date.text = line.divider; date.font = m.small
        date.layer.cornerRadius = m.date.height/2
        date.isHidden = m.date.isEmpty
        boundary.frame = m.boundary; boundary.font = m.small
        boundary.isHidden = m.boundary.isEmpty
        avatar.frame = m.avatar
        avatar.text = line.avatar.isEmpty ? String(line.name.prefix(1)).uppercased() : line.avatar
        avatar.backgroundColor = UIColor(hue: CGFloat(Palette.hue(line.author)), saturation: 0.6, brightness: 0.66, alpha: 1)
        bubble.frame = m.bubble
        bubble.backgroundColor = line.own ? .outgoing : .incoming
        path(line)
        sender.frame = m.sender; sender.text = line.name; sender.font = m.small
        quote.frame = m.quote; quote.font = m.small; quote.text = "   " + line.citation
        strip.frame = m.quote.isEmpty ? .zero : CGRect(x: m.quote.minX+1, y: m.quote.minY+3, width: 3, height: m.quote.height-6)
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
        links?.isHidden = !link
        body.isHidden = link || m.text.isEmpty
        file.frame = m.file
        file.image = m.file.isEmpty ? nil : UIImage(systemName: line.photo ? "photo" : "doc.fill")
        size.frame = m.file.isEmpty ? .zero : CGRect(x: m.text.minX, y: m.text.maxY+1, width: m.text.width, height: m.small.lineHeight+1)
        size.font = m.small
        size.text = m.file.isEmpty ? nil : ByteCountFormatter.string(fromByteCount: Int64(line.bytes), countStyle: .file)
        preview.frame = m.photo
        preview.isHidden = m.photo.isEmpty
        if shown != line.source {
            preview.image = nil
            shown = line.source
            if !shown.isEmpty {
                Pictures.shared.load(shown, name: line.id) { [weak self] image in
                    if self?.id == line.id && self?.shown == line.source { self?.preview.image = image }
                }
            }
        }
        info.frame = m.info; info.text = m.label; info.font = m.meta
        receipt.frame = m.receipt; receipt.mark = line.mark
        receipt.isHidden = !line.own || line.mark.isEmpty
        accessibilityLabel = [line.own ? "我" : line.name, line.citation, line.text, line.time, line.status]
            .filter { !$0.isEmpty }.joined(separator: "，")
        accessibilityIdentifier = "message." + (line.own ? "sent" : "received")
    }

    func contextMenuInteraction(_ interaction: UIContextMenuInteraction,
                                configurationForMenuAtLocation point: CGPoint) -> UIContextMenuConfiguration? {
        guard !id.isEmpty, bubble.bounds.contains(point) else { return nil }
        return actions?(id)
    }

    func containsQuote(_ point: CGPoint) -> Bool {
        !quote.frame.isEmpty && quote.frame.contains(convert(point, to: bubble))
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
