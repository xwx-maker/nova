import Foundation
import CoreGraphics
import ImageIO
for (i,box) in [CGRect(x:246,y:75,width:798,height:424),CGRect(x:246,y:617,width:798,height:524),CGRect(x:1620,y:5266,width:760,height:155)].enumerated(){
 let url=URL(fileURLWithPath:CommandLine.arguments[i==2 ? 2:1])
 let im=CGImageSourceCreateImageAtIndex(CGImageSourceCreateWithURL(url as CFURL,nil)!,0,nil)!.cropping(to:box)!
 let w=i==2 ? 288:432,h=Int((CGFloat(w)*box.height/box.width).rounded())
 let c=CGContext(data:nil,width:w,height:h,bitsPerComponent:8,bytesPerRow:w*4,space:CGColorSpaceCreateDeviceRGB(),bitmapInfo:CGImageAlphaInfo.premultipliedLast.rawValue)!
 c.interpolationQuality = .high
 c.draw(im,in:CGRect(x:0,y:0,width:w,height:h))
 let a=c.data!.assumingMemoryBound(to:UInt8.self)
 var out=[Int]()
 for y in 0..<h{
 var x=0
 func value(_ j:Int)->Int{
 let v=Int(a[(y*w+j)*4])
 return i==2 ? max(0,(v-40)*15/215):min(15,(v*15+120)/245)
 }
 while x<w{
 let b=value(x);var n=1
 while x+n<w && n<(b==0 ? 255:16) && value(x+n)==b {n+=1}
 if b==0 && n>16 {out += [0,n]} else if b==0 && n==1 {out += [0,1]} else {out.append(b*16+n-1)}
 x+=n
 }
 }
 print("#define MH\(i) \(h)\nstatic const u8 mark\(i)[]={"+out.map(String.init).joined(separator:",")+"};")
}
