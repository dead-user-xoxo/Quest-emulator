// Draws the Quest Emulator icon (black squircle, white headset) to a 1024 px PNG: swift make-icon.swift out.png
import AppKit
let size = 1024.0
let img = NSImage(size: NSSize(width: size, height: size))
img.lockFocus()
NSColor.clear.set(); NSRect(x: 0, y: 0, width: size, height: size).fill()
let tile = NSBezierPath(roundedRect: NSRect(x: 100, y: 100, width: 824, height: 824), xRadius: 185, yRadius: 185)
NSColor(calibratedWhite: 0.04, alpha: 1).set(); tile.fill()
// the headset, scaled from the 200-unit logo design onto the tile
func P(_ x: Double, _ y: Double) -> NSPoint { NSPoint(x: 512 + (x - 128) * 3.0, y: 512 - (y - 132) * 3.0) }
let v = NSBezierPath()
v.move(to: P(80, 84)); v.line(to: P(176, 84))
v.curve(to: P(216, 124), controlPoint1: P(200, 84), controlPoint2: P(216, 100)); v.line(to: P(216, 140))
v.curve(to: P(176, 180), controlPoint1: P(216, 164), controlPoint2: P(200, 180)); v.line(to: P(152, 180))
v.line(to: P(128, 154)); v.line(to: P(104, 180)); v.line(to: P(80, 180))
v.curve(to: P(40, 140), controlPoint1: P(56, 180), controlPoint2: P(40, 164)); v.line(to: P(40, 124))
v.curve(to: P(80, 84), controlPoint1: P(40, 100), controlPoint2: P(56, 84)); v.close()
NSColor.white.set(); v.fill()
NSColor(calibratedWhite: 0.04, alpha: 1).set()
for cx in [88.0, 168.0] { let c = P(cx, 132); NSBezierPath(ovalIn: NSRect(x: c.x - 66, y: c.y - 66, width: 132, height: 132)).fill() }
img.unlockFocus()
let rep = NSBitmapImageRep(data: img.tiffRepresentation!)!
try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: CommandLine.arguments[1]))
