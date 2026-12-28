import SwiftUI
import UIKit

enum Choice {
    case reply, copy, details, receive, preview, retry, resend, erase, locate
}

@MainActor @Observable
final class Viewport {
    let channel: String
    init(_ channel: String = "") { self.channel = channel }
    @ObservationIgnored weak var owner: Stream?
    var presented = false
    var bottom = true
    var arrivals = 0
    var last = 0
    var erase: Line?
    var retry: Line?
    var writing = false
    var quoteID = ""
}

struct Timeline: UIViewControllerRepresentable {
    @Environment(\.accessibilityDifferentiateWithoutColor) private var words
    let client: Client
    let channel: String
    let viewport: Viewport
    let reduced: Bool
    let onChoice: (Choice, Line) -> Void
    func makeUIViewController(context: Context) -> Stream { Stream() }
    func updateUIViewController(_ controller: Stream, context: Context) {
        controller.bind(viewport)
        guard channel == client.key else { return }
        controller.older = { if client.key == channel { client.send("older") } }
        controller.onChoice = onChoice
        controller.reduced = reduced
        controller.geometry = client.geometry
        controller.words = words
        controller.group = client.key.hasPrefix("g/")
        controller.writable = client.writable
        controller.more = client.chat.flag("older")
#if targetEnvironment(simulator)
        Probe.render(client.feed.rows.first?.id)
#endif
        controller.display(client.feed.rows, revision: client.feed.revision, revised: client.feed.revised)
        let detached = client.chat.flag("detached")
        controller.showLatest(!viewport.bottom || detached, count: viewport.arrivals) {
            guard client.key == channel else { return }
            if detached { client.send("latest") }
            viewport.last += 1
        }
        controller.jump(viewport.last)
        if !client.focusID.isEmpty {
            let id = client.focusID
            DispatchQueue.main.async { [weak controller] in
                guard client.key == channel, client.focusID == id, let controller, controller.viewport === viewport else { return }
                controller.locate(id)
                client.focusID = ""
            }
        }
    }
}

final class Stream: UIViewController, UICollectionViewDelegateFlowLayout {
    private(set) var viewport: Viewport?
    var older: (() -> Void)?
    var onChoice: ((Choice, Line) -> Void)?
    var group = false
    var writable = false
    var more = false
    var reduced = false
    var geometry: Geometry?
    var words = false {
        didSet {
            guard oldValue != words else { return }
            if isViewLoaded && !replacing && !applying { reflow() }
            else { sizes.removeAll(keepingCapacity: true) }
        }
    }
    private let layout = UICollectionViewFlowLayout()
    private let latest = UIButton(type: .system)
    private var arrivals = -1
    private var onLatest: (() -> Void)?
    private lazy var list = UICollectionView(frame: .zero, collectionViewLayout: layout)
    private var source: UICollectionViewDiffableDataSource<Int, String>!
    private var values = [String: Line]()
    private var ids = [String]()
    private var sizes = [String: Metrics]()
    private var revision = -1
    private var last = 0
    private var measured = CGSize.zero
    private var initial: ([Line], Int)?
    private var follow = true
    private var settling = false
    private var request = ""
    private var applying = false
    private var replacing = true
    private var deferred: ([Line], Int)?
    private var visible = false
    private var target = ""
#if targetEnvironment(simulator)
    private let probe = Probe()

    func scrollViewWillBeginDragging(_ scrollView: UIScrollView) { probe.begin() }
    func scrollViewDidEndDragging(_ scrollView: UIScrollView, willDecelerate decelerate: Bool) {
        if !decelerate { probe.end() }
    }
    func scrollViewDidEndDecelerating(_ scrollView: UIScrollView) { probe.end() }

    private func sample(_ anchor: (String, CGFloat)?, prepend: Bool, appended: Bool) {
        guard Probe.enabled, let (id, offset) = anchor, prepend || appended else { return }
        let index = source.indexPath(for: id)
        let attr = index.flatMap { layout.layoutAttributesForItem(at: $0) }
        let delta = attr.map { abs($0.frame.minY - list.contentOffset.y - offset) } ?? .infinity
        let shown = list.visibleCells.contains { cell in
            (cell as? Bubble)?.id == id && list.indexPath(for: cell) == index &&
                cell.frame.intersection(list.bounds).height > 0 && cell.window != nil
        }
        Probe.record(prepend ? "prepend" : "arrival", ["offset": delta.isFinite ? Double(delta) : -1,
                     "visible": shown && delta.isFinite ? 1 : 0, "rows": Double(ids.count)])
    }
#endif

    override func loadView() {
        layout.minimumInteritemSpacing = 0
        layout.minimumLineSpacing = 0
        layout.estimatedItemSize = .zero
        layout.sectionInset = UIEdgeInsets(top: 4, left: 0, bottom: 10, right: 0)
        list.backgroundColor = .clear
        list.alwaysBounceVertical = true
        list.contentInsetAdjustmentBehavior = .never
        list.keyboardDismissMode = .interactive
        list.delegate = self
        list.accessibilityIdentifier = "chat.timeline"
        list.register(Bubble.self, forCellWithReuseIdentifier: "line")
        // 将按钮放在滚动区之外，避免消息单元抢走触摸或辅助功能焦点。
        let root = UIView()
        root.backgroundColor = .clear
        view = root
        list.frame = root.bounds
        list.autoresizingMask = [.flexibleWidth, .flexibleHeight]
        root.addSubview(list)
        latest.translatesAutoresizingMaskIntoConstraints = false
        latest.accessibilityIdentifier = "chat.latest"
        latest.accessibilityLabel = "回到最新消息"
        latest.layer.shadowOpacity = 0.12
        latest.layer.shadowRadius = 5
        latest.layer.shadowOffset = CGSize(width: 0, height: 2)
        latest.isHidden = true
        latest.addTarget(self, action: #selector(returnToLatest), for: .touchUpInside)
        root.addSubview(latest)
        NSLayoutConstraint.activate([
            latest.widthAnchor.constraint(greaterThanOrEqualToConstant: 46),
            latest.heightAnchor.constraint(greaterThanOrEqualToConstant: 46),
            latest.trailingAnchor.constraint(equalTo: root.trailingAnchor, constant: -16),
            latest.bottomAnchor.constraint(equalTo: root.bottomAnchor, constant: -16)
        ])
        source = UICollectionViewDiffableDataSource<Int, String>(collectionView: list) { [weak self] list, index, key in
            let cell = list.dequeueReusableCell(withReuseIdentifier: "line", for: index) as! Bubble
            self?.configure(cell, key)
            return cell
        }
        let tap = UITapGestureRecognizer(target: self, action: #selector(tapped))
        tap.cancelsTouchesInView = false
        list.addGestureRecognizer(tap)
        registerForTraitChanges([UITraitPreferredContentSizeCategory.self, UITraitLegibilityWeight.self]) { (owner: Stream, _) in
            owner.reflow()
        }
    }

    func bind(_ page: Viewport) {
        guard viewport !== page else { return }
        loadViewIfNeeded()
#if targetEnvironment(simulator)
        Probe.binding(reusing: viewport != nil)
        probe.end()
#endif
        // 每次选择都换一份阅读状态，旧的快照完成前不能显示或操作旧内容。
        replacing = true
        viewport = page
        page.owner = self
        initial = nil
        deferred = nil
        request = ""
        target = ""
        last = 0
        follow = true
        settling = false
        onChoice = nil
        older = nil
        onLatest = nil
        more = false
        latest.isHidden = true
        list.alpha = 0
        list.accessibilityElementsHidden = true
        list.isUserInteractionEnabled = false
        list.stopScrollingAndZooming()
    }

    override func viewDidAppear(_ animated: Bool) {
        super.viewDidAppear(animated)
        visible = true
        report()
    }

    override func viewDidDisappear(_ animated: Bool) {
        super.viewDidDisappear(animated)
        visible = false
#if targetEnvironment(simulator)
        probe.end()
#endif
        report()
    }

    override func viewWillTransition(to size: CGSize, with coordinator: UIViewControllerTransitionCoordinator) {
        let page = viewport
        let anchor = isViewLoaded ? freeze() : nil
        super.viewWillTransition(to: size, with: coordinator)
        guard let anchor else { return }
        coordinator.animate(alongsideTransition: nil) { [weak self] _ in
            guard let self, self.viewport === page, !self.applying, !self.follow, !self.list.isDragging else { return }
            self.list.layoutIfNeeded()
            self.restore(anchor)
        }
    }

    override func viewDidLayoutSubviews() {
        super.viewDidLayoutSubviews()
        let size = list.bounds.size
        guard size.width > 1, size.height > 1, size != measured else { return }
        let width = measured.width != size.width
        measured = size
        if width { sizes.removeAll(keepingCapacity: true); layout.invalidateLayout() }
        if let next = initial {
            initial = nil
            display(next.0, revision: next.1)
            return
        }
        if !applying && !replacing {
            if width {
                list.layoutIfNeeded()
                updateVisible()
            }
            if follow && !settling { pin(false) }
            report()
        }
    }

    private func reflow() {
        let anchor = freeze()
        sizes.removeAll()
        layout.invalidateLayout()
        list.layoutIfNeeded()
        updateVisible()
        restore(anchor)
    }

    func showLatest(_ shown: Bool, count: Int, action: @escaping () -> Void) {
        onLatest = action
        latest.isHidden = !shown
        guard shown, arrivals != count else { return }
        arrivals = count
        var style = UIButton.Configuration.filled()
        style.baseBackgroundColor = .incoming
        style.baseForegroundColor = .ink
        style.cornerStyle = .capsule
        style.contentInsets = NSDirectionalEdgeInsets(top: 10, leading: 12, bottom: 10, trailing: 12)
        style.image = UIImage(systemName: "arrow.down")
        style.imagePadding = count > 0 ? 5 : 0
        style.title = count > 0 ? String(count) : nil
        latest.configuration = style
        latest.accessibilityValue = count > 0 ? "\(count) 条新消息" : nil
    }

    @objc private func returnToLatest() { onLatest?() }

    func jump(_ value: Int) {
        guard last != value else { return }
        last = value
        follow = true
        if !applying {
            pin(!reduced)
            report()
        }
    }

    func display(_ rows: [Line], revision next: Int, revised: Range<Int>? = nil) {
        loadViewIfNeeded()
        guard replacing || revision != next else { return }
        // 等到窗口给出实际宽度再排版，避免先按零宽度量一遍整页。
        if replacing && (list.bounds.width <= 1 || list.bounds.height <= 1) {
            initial = (rows, next)
            return
        }
        initial = nil
        guard !applying else { deferred = (rows, next); return }
        let opening = replacing
        if opening {
            replacing = false
            ids.removeAll(keepingCapacity: true)
            values.removeAll(keepingCapacity: true)
            sizes.removeAll(keepingCapacity: true)
            layout.invalidateLayout()
        }
        if !opening, next == revision &+ 1, let range = revised, ids.count == rows.count,
           range.allSatisfy({ ids[$0] == rows[$0].id }) {
            let anchor = freeze()
            var resize = false
            for line in rows[range] {
                values[line.id] = line
                if let old = sizes.removeValue(forKey: line.id), measure(line).height != old.height { resize = true }
                if let index = source.indexPath(for: line.id), let cell = list.cellForItem(at: index) as? Bubble {
                    configure(cell, line.id)
                }
            }
            revision = next
            if resize {
                layout.invalidateLayout()
                list.layoutIfNeeded()
                restore(anchor)
            }
            return
        }
        let anchor = freeze()
        let previous = ids
        let old = values
        let index = rows.map(\.id)
        let appended = !previous.isEmpty && index.count > previous.count && index.starts(with: previous)
        let prepend = !previous.isEmpty && index.count > previous.count && index.last == previous.last
        let changed = rows.compactMap { row -> String? in
            guard let prior = old[row.id], prior.revision != row.revision else { return nil }
            return row.id
        }
        if prepend { request = "" }
        if !follow && appended {
            let count = rows.suffix(index.count - previous.count).filter { !$0.own }.count
            let page = viewport
            DispatchQueue.main.async { [weak self] in
                if self?.viewport === page { page?.arrivals += count }
            }
        }
        values = Dictionary(uniqueKeysWithValues: rows.map { ($0.id, $0) })
        ids = index
        revision = next
        for id in changed { sizes.removeValue(forKey: id) }
        if sizes.count > index.count + 64 { sizes = sizes.filter { values[$0.key] != nil } }
        if !opening && index == previous && changed.isEmpty { return }
        applying = true
        var snapshot = NSDiffableDataSourceSnapshot<Int, String>()
        snapshot.appendSections([0])
        snapshot.appendItems(index)
        snapshot.reconfigureItems(changed)
        let animate = appended && !reduced && follow && index.count - previous.count < 4 && !list.isDragging
        let finish: () -> Void = { [weak self] in
            guard let self else { return }
            if self.replacing {
                self.applying = false
                if let pending = self.deferred {
                    self.deferred = nil
                    self.display(pending.0, revision: pending.1)
                }
                return
            }
            if opening && self.follow && rows.count > 1 {
                // 首次定位到最后一屏，避免先创建顶部一屏再立即回收。
                let inset = self.layout.sectionInset
                let height = rows.reduce(inset.top + inset.bottom) { $0 + self.measure($1).height }
                let y = max(0, height - self.list.bounds.height)
                self.list.setContentOffset(CGPoint(x: 0, y: y), animated: false)
            }
            self.list.layoutIfNeeded()
            self.applying = false
            self.restore(anchor)
            if opening {
                self.list.layoutIfNeeded()
                self.list.alpha = 1
                self.list.isUserInteractionEnabled = true
                self.list.accessibilityElementsHidden = false
            }
#if targetEnvironment(simulator)
            self.list.layoutIfNeeded()
            self.sample(anchor, prepend: prepend, appended: appended)
            Probe.complete(index.first)
#endif
            self.report()
            if let pending = self.deferred {
                self.deferred = nil
                self.display(pending.0, revision: pending.1)
            } else if !self.target.isEmpty {
                let id = self.target
                self.target = ""
                self.locate(id)
            }
        }
#if targetEnvironment(simulator)
        Probe.submitted(index.first)
#endif
        // 首屏没有旧消息可比较，后续变化继续按稳定标识增量更新。
        if previous.isEmpty {
            source.applySnapshotUsingReloadData(snapshot, completion: finish)
        } else {
            source.apply(snapshot, animatingDifferences: animate, completion: finish)
        }
    }

    private func measure(_ line: Line) -> Metrics {
        if let saved = sizes[line.id] { return saved }
#if targetEnvironment(simulator)
        let start = CACurrentMediaTime()
        defer { Probe.elapsed("geometry", since: start) }
#endif
        let width = max(1, list.bounds.width)
        let value = geometry?.size(line, width: width, traits: traitCollection, group: group, words: words)
            ?? Metrics(line, width: width, traits: traitCollection, group: group, words: words)
        if list.bounds.width > 1 { sizes[line.id] = value }
        return value
    }

    private func configure(_ cell: Bubble, _ key: String) {
        guard let line = values[key] else { return }
        let reply: (() -> Void)? = writable ? { [weak self] in self?.onChoice?(.reply, line) } : nil
        let metrics = measure(line)
#if targetEnvironment(simulator)
        let start = CACurrentMediaTime()
        defer { Probe.elapsed("cells", since: start) }
#endif
        cell.show(line, layout: metrics, respond: reply)
        cell.actions = { [weak self] id in self?.menu(for: id) }
        if line.attachment {
            cell.activate = { [weak self] id in
                guard let self, !self.replacing, let current = self.values[id], current.attachment,
                      let choose = self.onChoice else { return false }
                choose(current.photo ? .preview : .receive, current)
                return true
            }
        }
        var actions: [UIAccessibilityCustomAction] = []
        if writable {
            actions.append(UIAccessibilityCustomAction(name: "回复") { [weak self] _ in
                self?.onChoice?(.reply, line); return true
            })
        }
        actions.append(UIAccessibilityCustomAction(name: line.attachment ? "导出文件" : "复制") { [weak self] _ in
            self?.onChoice?(line.attachment ? .receive : .copy, line); return true
        })
        cell.accessibilityCustomActions = actions
    }

    private func updateVisible() {
        for case let cell as Bubble in list.visibleCells { configure(cell, cell.id) }
    }

    private func freeze() -> (String, CGFloat)? {
        guard !follow, list.bounds.height > 0 else { return nil }
        // 优先保留靠近阅读中心的完整消息，跳过边缘刚好移出屏幕的单元。
        let bounds = list.bounds
        let focus = bounds.minY + bounds.height * 0.4
        let options = list.visibleCells.compactMap { cell -> (String, CGFloat, CGFloat)? in
            guard let cell = cell as? Bubble, let path = list.indexPath(for: cell),
                  let id = source.itemIdentifier(for: path), id == cell.id,
                  let frame = layout.layoutAttributesForItem(at: path)?.frame,
                  frame.intersection(bounds).height > 0 else { return nil }
            let score = abs(frame.midY - focus) + (frame.minY >= bounds.minY && frame.maxY <= bounds.maxY ? 0 : bounds.height)
            return (id, frame.minY - bounds.minY, score)
        }
        guard let item = options.min(by: { $0.2 < $1.2 }) else { return nil }
        return (item.0, item.1)
    }

    private func restore(_ anchor: (String, CGFloat)?) {
        if follow { pin(false); return }
        if let (id, offset) = anchor, let index = source.indexPath(for: id),
           let attr = layout.layoutAttributesForItem(at: index) {
            let value = min(max(0, attr.frame.minY - offset), max(0, list.contentSize.height - list.bounds.height))
            list.setContentOffset(CGPoint(x: 0, y: value), animated: false)
        }
    }

    private func pin(_ animated: Bool) {
        let end = max(0, list.contentSize.height - list.bounds.height)
        // 正在滚回底部时保留未读状态，直到最终内容真正进入视口。
        settling = animated && abs(end - list.contentOffset.y) > 0.5
        guard abs(end - list.contentOffset.y) > 0.5 else { return }
        list.setContentOffset(CGPoint(x: 0, y: end), animated: settling)
    }

    func scrollViewDidEndScrollingAnimation(_ scrollView: UIScrollView) {
        guard settling else { return }
        settling = false
        follow = scrollView.contentSize.height - scrollView.bounds.height - scrollView.contentOffset.y <= 36
        report()
    }

    func locate(_ id: String) {
        if applying || initial != nil { target = id; return }
        let hits = ids.filter { $0 == id || values[$0]?.message == id }
        guard hits.count == 1, let item = hits.first, let index = source.indexPath(for: item) else { return }
        follow = false
        settling = false
        list.scrollToItem(at: index, at: .centeredVertically, animated: false)
        list.layoutIfNeeded()
        if let cell = list.cellForItem(at: index) as? Bubble {
#if targetEnvironment(simulator)
            if cell.window != nil, cell.id == item, cell.frame.intersects(list.bounds), let line = values[item] {
                Probe.located(line)
            }
#endif
            let color = cell.bubble.backgroundColor
            cell.bubble.backgroundColor = .systemYellow.withAlphaComponent(0.42)
            UIView.animate(withDuration: reduced ? 0 : 0.65, delay: 0.2, options: [.allowUserInteraction]) {
                cell.bubble.backgroundColor = color
            }
        }
        report()
    }

    private func report() {
        guard let page = viewport, !replacing, list.alpha > 0 else { return }
        let end = follow && !settling
        DispatchQueue.main.async { [weak self] in
            guard let self, self.viewport === page, page.owner === self, !self.replacing,
                  self.list.alpha > 0, (self.follow && !self.settling) == end else { return }
            let shown = self.visible && self.list.window != nil && self.list.bounds.height > 0
#if targetEnvironment(simulator)
            if Probe.enabled, shown, let id = self.ids.first, self.list.visibleCells.contains(where: { view in
                guard let cell = view as? Bubble, cell.window != nil,
                      let path = self.list.indexPath(for: cell) else { return false }
                return cell.frame.intersects(self.list.bounds) && self.source.itemIdentifier(for: path) == cell.id &&
                    self.values[cell.id] != nil && (!end || cell.id == self.ids.last)
            }) {
                Probe.ready(id, count: self.ids.count)
            }
#endif
            if self.viewport?.presented != shown { self.viewport?.presented = shown }
            if self.viewport?.bottom != end { self.viewport?.bottom = end }
            if end && self.viewport?.arrivals != 0 { self.viewport?.arrivals = 0 }
        }
    }

    func scrollViewDidScroll(_ scroll: UIScrollView) {
        guard !replacing && !applying && (scroll.isDragging || scroll.isDecelerating || scroll.isTracking) else { return }
        let end = scroll.contentSize.height - scroll.bounds.height - scroll.contentOffset.y <= 36
        if end != follow || settling {
            settling = false
            follow = end
            report()
        }
        if scroll.contentOffset.y < 100, more, let id = ids.first, id != request {
            request = id
            older?()
        }
    }

    func collectionView(_ view: UICollectionView, layout: UICollectionViewLayout, sizeForItemAt index: IndexPath) -> CGSize {
        let width = max(1, view.bounds.width)
        guard ids.indices.contains(index.item), let line = values[ids[index.item]] else {
            return CGSize(width: width, height: 1)
        }
        return CGSize(width: width, height: measure(line).height)
    }

    @objc private func tapped(_ gesture: UITapGestureRecognizer) {
        let point = gesture.location(in: list)
        guard let index = list.indexPathForItem(at: point),
              let cell = list.cellForItem(at: index) as? Bubble, let line = values[cell.id] else {
            list.window?.endEditing(true)
            return
        }
        if !line.reply.isEmpty && cell.containsQuote(gesture.location(in: cell)) {
            onChoice?(.locate, line)
        } else if line.attachment && cell.bubble.frame.contains(gesture.location(in: cell)) {
            onChoice?(line.photo ? .preview : .receive, line)
        } else {
            list.window?.endEditing(true)
        }
    }

    private func menu(for id: String) -> UIContextMenuConfiguration? {
        guard let line = values[id] else { return nil }
        return UIContextMenuConfiguration(identifier: id as NSString, previewProvider: nil) { [weak self] _ in
            guard let self else { return nil }
            func item(_ name: String, _ image: String, _ event: Choice, destructive: Bool = false) -> UIAction {
                UIAction(title: name, image: UIImage(systemName: image), attributes: destructive ? .destructive : []) { [weak self] _ in
                    guard let current = self?.values[id] else { return }
                    self?.onChoice?(event, current)
                }
            }
            var items: [UIMenuElement] = []
            if self.writable { items.append(item("回复", "arrowshape.turn.up.left", .reply)) }
            if !line.attachment { items.append(item("复制", "doc.on.doc", .copy)) }
            if line.photo { items.append(item("查看图片", "photo", .preview)) }
            if line.attachment { items.append(item("导出到文件", "square.and.arrow.up", .receive)) }
            if line.own { items.append(item("消息详情", "info.circle", .details)) }
            if self.writable && line.retry { items.append(item("重试", "arrow.clockwise", .retry)) }
            if self.writable && line.resend { items.append(item("重新发送", "paperplane", .resend)) }
            if !line.pending { items.append(item("在本机删除", "trash", .erase, destructive: true)) }
            return UIMenu(children: items)
        }
    }
}
