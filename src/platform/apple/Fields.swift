import Foundation

typealias Fields = [String: Any]
extension Dictionary where Key == String, Value == Any {
    func str(_ name: String) -> String { self[name] as? String ?? "" }
    func flag(_ name: String) -> Bool { self[name] as? Bool ?? false }
    func int(_ name: String) -> Int { self[name] as? Int ?? 0 }
    func row(_ name: String) -> Fields { self[name] as? Fields ?? [:] }
    func rows(_ name: String) -> [Fields] { self[name] as? [Fields] ?? [] }
}
