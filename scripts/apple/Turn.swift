import XCTest

final class Turn: XCTestCase {
    @MainActor
    func testLandscape() throws {
        let app = XCUIApplication(bundleIdentifier: "org.cipherchat.mobile")
        guard app.state != .notRunning else {
            XCTFail("CipherChat must already be running")
            return
        }
        app.activate()
        XCTAssertTrue(app.wait(for: .runningForeground, timeout: 30))
        XCUIDevice.shared.orientation = .landscapeRight
        // 等待主机核对窗口尺寸、截取两种布局并结束测试应用。
        XCTAssertTrue(app.wait(for: .notRunning, timeout: 120))
    }
}
