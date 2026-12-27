import SwiftUI

struct Home: View {
    @Environment(Client.self) private var client
    @State private var search = ""
    var body: some View {
        NavigationSplitView {
            List(client.inbox.filter { search.isEmpty || $0.name.localizedStandardContains(search) }) { item in
                VStack(alignment: .leading) {
                    Text(item.name).font(.headline)
                    Text(item.row.str("preview")).lineLimit(1).foregroundStyle(.secondary)
                }
            }
            .listStyle(.plain).navigationTitle("聊天")
            .searchable(text: $search, prompt: "搜索会话")
            .toolbar {
                Button("退出登录", systemImage: "rectangle.portrait.and.arrow.right") {
                    client.send("logout")
                }
            }
            .overlay {
                if client.inbox.isEmpty {
                    ContentUnavailableView("暂无会话", systemImage: "bubble.left.and.bubble.right")
                }
            }
            .record("inbox")
        } detail: {
            ContentUnavailableView("选择一个会话", systemImage: "text.bubble")
        }
    }
}
