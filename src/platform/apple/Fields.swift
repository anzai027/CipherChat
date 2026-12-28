import Foundation

// 与服务器一致，先检查原始字符，再统一英文字母大小写。
enum Username {
    static func normalized(_ text: String) -> String? {
        var value = text.trimmingCharacters(in: .whitespacesAndNewlines)
        if value.first == "@" { value.removeFirst() }
        guard (3...24).contains(value.utf8.count), value.utf8.allSatisfy({
            (65...90).contains($0) || (97...122).contains($0) || (48...57).contains($0) || $0 == 95
        }) else { return nil }
        return value.lowercased()
    }
}

// 注册与修改资料共用提示，提交时仍由 Panel 和服务器校验。
enum Nickname {
    static func issue(_ text: String) -> String {
        let units = text.trimmingCharacters(in: .whitespacesAndNewlines).unicodeScalars
        if units.isEmpty { return "请填写昵称。" }
        if units.count > 24 { return "昵称最多 24 个字。" }
        for ch in units where ch != "_" && ch != "-" {
            switch ch.properties.generalCategory {
            case .uppercaseLetter, .lowercaseLetter, .titlecaseLetter, .modifierLetter, .otherLetter,
                 .decimalNumber, .letterNumber, .otherNumber: continue
            default: return "昵称可用汉字、字母、数字、下划线或短横线，请去掉空格和其他符号。"
            }
        }
        return ""
    }
}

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
