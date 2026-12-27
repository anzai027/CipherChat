import Foundation

// 两次输入须与业务层使用的 UTF-8 字节一致。
enum Password {
    static func same(_ first: String, _ second: String) -> Bool {
        first.utf8.elementsEqual(second.utf8)
    }
    static func fits(_ text: String) -> Bool {
        (12...256).contains(text.utf8.count)
    }
    static func lock(_ text: String) -> Bool {
        text.count >= 8 && text.utf8.count <= 256
    }
}

// 群资料提交只针对打开编辑器时的账号、群聊和成员版本。
struct GroupTarget: Equatable {
    let session: Int
    let key: String
    let version: String
    func matches(_ current: GroupTarget) -> Bool {
        key.hasPrefix("g/") && key.count > 2 && !version.isEmpty && self == current
    }
}

typealias Fields = [String: Any]
extension Dictionary where Key == String, Value == Any {
    func str(_ name: String) -> String { self[name] as? String ?? "" }
    func flag(_ name: String) -> Bool { self[name] as? Bool ?? false }
    func int(_ name: String) -> Int { self[name] as? Int ?? 0 }
    func row(_ name: String) -> Fields { self[name] as? Fields ?? [:] }
    func rows(_ name: String) -> [Fields] { self[name] as? [Fields] ?? [] }
}
