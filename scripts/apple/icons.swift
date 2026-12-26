import AppKit

// 用同一套品牌路径绘制无透明边缘的主屏图标。
let url = URL(fileURLWithPath: CommandLine.arguments[1])
let context = CGContext(data: nil, width: 1024, height: 1024, bitsPerComponent: 8, bytesPerRow: 0,
                        space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!
context.translateBy(x: 0, y: 1024)
context.scaleBy(x: 16, y: -16)
context.setFillColor(red: 16/255, green: 96/255, blue: 72/255, alpha: 1)
context.fill(CGRect(x: 0, y: 0, width: 64, height: 64))
context.setStrokeColor(red: 205/255, green: 1, blue: 227/255, alpha: 1)
context.setLineWidth(5)
context.setLineCap(.round)
context.setLineJoin(.round)
context.move(to: CGPoint(x: 32, y: 11))
context.addCurve(to: CGPoint(x:17, y:46), control1: CGPoint(x:5,y:11), control2: CGPoint(x:4,y:39))
context.addLine(to: CGPoint(x:14,y:55))
context.addLine(to: CGPoint(x:28,y:50))
context.addCurve(to: CGPoint(x:32,y:11), control1: CGPoint(x:62,y:54), control2: CGPoint(x:61,y:11))
context.closePath()
context.strokePath()
context.addArc(center: CGPoint(x:33.4, y:30.5), radius:10, startAngle:-0.85, endAngle:0.85, clockwise:true)
context.strokePath()
let image = NSBitmapImageRep(cgImage:context.makeImage()!)
try image.representation(using:.png, properties:[:])!.write(to:url)
