import QtQuick
import QtTest
import "../../modules/desktop"
import "../../modules/desktop/snow.js" as Snow

TestCase {
    id: test
    name: "DesktopSnow"
    when: windowShown
    width: 400; height: 300
    visible: true

    SnowField { id: field; anchors.fill: parent }
    function test_policy() {
        for (let m = 0; m < 12; ++m) {
            compare(Snow.enabled("winter", m, false, false, false), [11, 0, 1].includes(m))
            verify(Snow.enabled("on", m, false, false, false))
            verify(!Snow.enabled("off", m, false, false, false))
        }
        verify(!Snow.enabled("on", 0, true, false, false))
        verify(!Snow.enabled("on", 0, false, true, false))
        verify(!Snow.enabled("winter", 0, false, false, true))
        const full = {fullscreen:true, screens:["left"]}
        compare(Snow.screens(["left","right"], [full]), ["right"])
        full.minimized = true
        compare(Snow.screens(["left","right"], [full]), ["left","right"])
    }
    function test_placement() {
        const s = {name:"DP-1", x:-1600, y:200, width:1600, height:900}
        const wf = [{x:40,y:25,w:100,output:"DP-1"}, {x:30,y:2,w:20,output:"eDP-1"}]
        const hypr = [{x:-1560,y:225,w:100}, {x:10,y:215,w:100}]
        const edges = Snow.ledges(wf,s,false)
        compare(edges, [{x:40,y:25,w:100}])
        compare(Snow.ledges(hypr,s,true), edges)
        edges.push({x:0,y:23,w:100})
        compare(Snow.landing(edges,45,20,28), edges[1])
        compare(Snow.landing(edges,140,20,28), null)
        compare(Snow.landing(edges,40,23,25), edges[0])
    }
    function test_pool() {
        tryVerify(() => field.elapsed > 0)
        compare(field.count, 6)
        const f = field.children.find(c => typeof c.advance === "function")
        verify(!!f)
        field.edges = [{ x:0, y:100, w:400 }]
        f.x = 50
        f.y = 99 - f.height
        f.advance(0.1, 0)
        compare(f.y + f.height, 100)
        verify(!!f.edge)
        field.edges = [{ x:0, y:100, w:400 }]
        verify(!!f.edge)
        field.edges = [{ x:10, y:100, w:400 }]
        compare(f.edge, null)
        const before = f.x
        f.advance(0.05, 0)
        verify(f.x < before && f.y + f.height > 100)
        field.visitAt = 0
        wait(100)
        field.visible = false
        const elapsed = field.elapsed
        wait(160)
        compare(field.elapsed, elapsed)
        field.visible = true
        tryVerify(() => field.elapsed > elapsed)
        field.density = 2000
        compare(field.count, 160)
    }
}
