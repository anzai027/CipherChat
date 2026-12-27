import UIKit

enum Palette {
    private static let hues: [Double] = [0.456, 0.57, 0.08, 0.64, 0.95, 0.515, 0.77, 0.384]
    static func status(_ mark: String) -> String {
        switch mark {
        case "sending": return "发送中"
        case "saved": return "服务器已收"
        case "double": return "已解密"
        case "read": return "已读"
        default: return ""
        }
    }

    static func hue(_ key: String) -> Double {
        let id = key.hasPrefix("p/") ? key.dropFirst(2) : key[...]
        return hues[id.utf8.reduce(0) { ($0 &* 31 &+ Int($1)) & 0xffff } % hues.count]
    }
}

extension UIColor {
    static let ink = UIColor { traits in
        traits.userInterfaceStyle == .dark ? UIColor(red: 0.54, green: 0.9, blue: 0.75, alpha: 1) :
            UIColor(red: 0.05, green: 0.39, blue: 0.29, alpha: 1)
    }
    static let stamp = UIColor { traits in
        let dark = traits.userInterfaceStyle == .dark
        if traits.accessibilityContrast == .high {
            return dark ? UIColor(red: 0.94, green: 0.96, blue: 0.98, alpha: 1)
                        : UIColor(red: 0.18, green: 0.22, blue: 0.25, alpha: 1)
        }
        return dark ? UIColor(red: 0.77, green: 0.83, blue: 0.86, alpha: 1)
                    : UIColor(red: 0.32, green: 0.38, blue: 0.41, alpha: 1)
    }
    static let receipt = UIColor { traits in
        let dark = traits.userInterfaceStyle == .dark
        if traits.accessibilityContrast == .high {
            return dark ? UIColor(red: 0.72, green: 0.90, blue: 1, alpha: 1)
                        : UIColor(red: 0.02, green: 0.24, blue: 0.53, alpha: 1)
        }
        return dark ? UIColor(red: 0.53, green: 0.80, blue: 1, alpha: 1)
                    : UIColor(red: 0.035, green: 0.35, blue: 0.68, alpha: 1)
    }
    static let outgoing = UIColor { traits in
        traits.userInterfaceStyle == .dark ? UIColor(red: 0.10, green: 0.29, blue: 0.26, alpha: 1) :
            UIColor(red: 0.80, green: 0.95, blue: 0.88, alpha: 1)
    }
    static let incoming = UIColor { traits in
        traits.userInterfaceStyle == .dark ? UIColor(white: 0.16, alpha: 1) : .white
    }
}
