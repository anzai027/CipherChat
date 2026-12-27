import UIKit

extension UIColor {
    static let ink = UIColor { traits in
        traits.userInterfaceStyle == .dark ? UIColor(red: 0.54, green: 0.9, blue: 0.75, alpha: 1) :
            UIColor(red: 0.05, green: 0.39, blue: 0.29, alpha: 1)
    }
    static let outgoing = UIColor { traits in
        traits.userInterfaceStyle == .dark ? UIColor(red: 0.10, green: 0.29, blue: 0.26, alpha: 1) :
            UIColor(red: 0.80, green: 0.95, blue: 0.88, alpha: 1)
    }
    static let incoming = UIColor { traits in
        traits.userInterfaceStyle == .dark ? UIColor(white: 0.16, alpha: 1) : .white
    }
}
