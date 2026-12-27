import SwiftUI

struct Export: Identifiable {
    let id = UUID()
    let message: String
    let name: String
    let bytes: Int?
}

struct ExportSheet: ViewModifier {
    @Binding var file: Export?
    let save: (Export) -> Void
    @State private var choice: Export?
    @Environment(\.dynamicTypeSize) private var size

    func body(content: Content) -> some View {
        content.sheet(item: $file, onDismiss: {
            defer { choice = nil }
            if let choice { save(choice) }
        }) { item in
            NavigationStack {
                List {
                    Section {
                        Label {
                            VStack(alignment: .leading, spacing: 4) {
                                Text(item.name).lineLimit(3).truncationMode(.middle)
                                if let count = item.bytes {
                                    Text(ByteCountFormatter.string(fromByteCount: Int64(count), countStyle: .file))
                                        .font(.footnote).foregroundStyle(.secondary)
                                }
                            }
                        } icon: {
                            Image(systemName: "doc").foregroundStyle(Color.jade)
                        }
                    } footer: {
                        Text("保存的副本不再受 CipherChat 加密和应用锁保护。选择云盘时，文件可能会同步到其他设备。")
                    }
                    Button {
                        choice = item
                        file = nil
                    } label: {
                        Label("选择保存位置", systemImage: "folder")
                            .frame(maxWidth: .infinity)
                    }.accessibilityIdentifier("export.proceed")
                }
                .navigationTitle("导出文件").navigationBarTitleDisplayMode(.inline)
                .toolbar {
                    ToolbarItem(placement: .cancellationAction) {
                        Button("取消") { choice = nil; file = nil }
                            .accessibilityIdentifier("export.cancel")
                    }
                }
            }
            .presentationDetents(size.isAccessibilitySize ? [.large] : [.medium, .large])
            .presentationDragIndicator(.visible)
        }
    }
}

struct Viewer: View {
    let photo: Picture
    let finish: (Int?) -> Void
    @State private var file: Export?
    @State private var image: UIImage?
    @State private var failure = false
    @State private var zoomed = false
    @State private var distance: CGFloat = 0
    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()
            if let image {
                Zoom(image: image, zoomed: $zoomed)
                    .offset(y: distance).simultaneousGesture(drag)
            } else if failure {
                Text("无法预览此图片，请尝试导出文件。").foregroundStyle(.white)
            } else { ProgressView().tint(.white) }
        }
        .safeAreaInset(edge: .top) {
            HStack {
                Button("关闭", systemImage: "xmark") { close() }.labelStyle(.iconOnly).frame(width: 44, height: 44)
                    .accessibilityIdentifier("viewer.close")
                Spacer()
                Text(photo.name).lineLimit(1).truncationMode(.middle)
                Spacer()
                Button("导出", systemImage: "square.and.arrow.up") {
                    file = Export(id: photo.id, name: photo.name, bytes: nil)
                }.labelStyle(.iconOnly).frame(width: 44, height: 44)
                    .accessibilityIdentifier("viewer.export")
            }.foregroundStyle(.white).padding(.horizontal, 10)
        }
        .safeAreaInset(edge: .bottom) {
            if photo.previous || photo.next {
                HStack {
                    Button("上一张", systemImage: "chevron.left") { close(-1) }.disabled(!photo.previous)
                    Spacer()
                    Button("下一张", systemImage: "chevron.right") { close(1) }.disabled(!photo.next)
                }.padding()
            }
        }
        .background(.black).preferredColorScheme(.dark)
        .modifier(ExportSheet(file: $file) { item in
            if item.id == photo.id { finish(nil) }
        })
        .task(id: photo.id) {
            let url = URL(fileURLWithPath: photo.path)
            let result = await Task.detached(priority: .userInitiated) {
                guard let size = try? url.resourceValues(forKeys: [.fileSizeKey]).fileSize,
                      size <= 100 * 1024 * 1024,
                      let bytes = try? Data(contentsOf: url, options: [.mappedIfSafe]) else { return nil as UIImage? }
                return Pictures.decode(data: bytes, pixels: 3200)
            }.value
            if !Task.isCancelled { image = result; failure = result == nil }
        }
    }
    private var drag: some Gesture {
        DragGesture().onChanged { gesture in
            if !zoomed && abs(gesture.translation.height) > abs(gesture.translation.width) {
                distance = gesture.translation.height
            }
        }.onEnded { _ in
            if abs(distance) > 100 && !zoomed { close() }
            else { withAnimation(.snappy) { distance = 0 } }
        }
    }
    private func close(_ step: Int = 0) {
        finish(step)
    }
}

private struct Zoom: UIViewRepresentable {
    let image: UIImage
    @Binding var zoomed: Bool
    final class Canvas: UIScrollView, UIScrollViewDelegate {
        let photo = UIImageView()
        var changed: ((Bool) -> Void)?
        private var prior = CGSize.zero
        override init(frame: CGRect) {
            super.init(frame: frame)
            delegate = self
            accessibilityIdentifier = "viewer.canvas"
            accessibilityLabel = "图片预览"
            accessibilityValue = "100%"
            minimumZoomScale = 1
            maximumZoomScale = 6
            showsHorizontalScrollIndicator = false
            showsVerticalScrollIndicator = false
            photo.contentMode = .scaleAspectFit
            addSubview(photo)
            let tap = UITapGestureRecognizer(target: self, action: #selector(toggle))
            tap.numberOfTapsRequired = 2
            addGestureRecognizer(tap)
        }
        required init?(coder: NSCoder) { fatalError() }
        override func layoutSubviews() {
            super.layoutSubviews()
            if prior != bounds.size {
                prior = bounds.size
                zoomScale = 1
                photo.frame = CGRect(origin: .zero, size: prior)
                contentSize = prior
            }
        }
        func viewForZooming(in scrollView: UIScrollView) -> UIView? { photo }
        func scrollViewDidZoom(_ scrollView: UIScrollView) {
            accessibilityValue = String(Int((zoomScale * 100).rounded())) + "%"
            changed?(zoomScale > 1.01)
        }
        @objc private func toggle(_ gesture: UITapGestureRecognizer) {
            let point = gesture.location(in: photo)
            if zoomScale > 1 { setZoomScale(1, animated: true) }
            else { zoom(to: CGRect(x: point.x-bounds.width/5, y: point.y-bounds.height/5,
                                   width: bounds.width/2.5, height: bounds.height/2.5), animated: true) }
        }
    }
    func makeUIView(context: Context) -> Canvas { Canvas() }
    func updateUIView(_ view: Canvas, context: Context) {
        view.photo.image = image
        view.changed = { active in if zoomed != active { zoomed = active } }
    }
}
