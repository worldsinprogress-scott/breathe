import QtQuick

Item {
    id: root
    width: 396; height: 396
    readonly property var s: host.state
    readonly property bool reduced: s.reduced
    property real diameter: s.size
    property bool over: false
    readonly property real offset: (s.playing ? Math.max(84,s.size)*.76 : s.size*.52)+7
    property bool ready: false
    function mask() {
        if (ready) host.region(diameter,over,s.above)
    }
    function motion() {
        // Resolve the previous transition even if no frame was delivered
        // during the reset between two sessions.
        if (breath.running) {
            breath.stop()
            diameter=host.motionDiameter()
        }
        floatCycle.stop()
        if (reduced) diameter=s.target
        else if (s.playing || Math.abs(diameter-s.size)>.5) {
            host.beginMotion(diameter,s.target)
            breath.start()
        } else if (s.mode===0) floatCycle.start()
        mask()
    }
    onDiameterChanged: if (Math.round(diameter*2)!==last) { last=Math.round(diameter*2); mask() }
    property int last: -1
    onOverChanged: mask()
    onOffsetChanged: mask()
    onSChanged: mask()
    Component.onCompleted: {ready=true;motion()}
    Connections {target:host; function onAnimate(){root.motion()} }
    FrameAnimation {
        id: breath
        onTriggered: {
            root.diameter=host.motionDiameter()
            if (root.diameter===root.s.target) {
                stop()
                if (!root.reduced && root.s.mode===0) floatCycle.start()
            }
        }
    }
    SequentialAnimation {
        id: floatCycle;loops:Animation.Infinite
        NumberAnimation {target:root;property:"diameter";from:root.s.size;to:root.s.size*1.037;duration:6000;easing.type:Easing.InOutSine}
        NumberAnimation {target:root;property:"diameter";to:root.s.size;duration:6000;easing.type:Easing.InOutSine}
    }
    Item {
        id: glass
        anchors.centerIn:parent; width:root.diameter;height:width
        opacity:root.s.playing?Math.max(.82, root.s.opacity):root.s.opacity
        layer.enabled:true
        layer.textureSize:Qt.size(576,576)
        Repeater {
            model:5
            Item {
                id: pair
                required property int index
                anchors.fill:parent
                opacity:root.s.mode===index?1:0
                visible:opacity>0
                Behavior on opacity {enabled:!root.reduced;NumberAnimation{duration:720}}
                Image {
                    anchors.fill:parent;source:root.s.assets+"glass"+pair.index+"0.png";mipmap:true
                    SequentialAnimation on rotation {
                        running:!root.reduced && pair.visible && root.s.mode<3 && root.s.mode===pair.index
                        loops:Animation.Infinite
                        NumberAnimation{from:0;to:root.s.playing?-21.77:-9.17;duration:root.s.playing?5000:10500;easing.type:Easing.InOutSine}
                        NumberAnimation{to:0;duration:root.s.playing?5000:10500;easing.type:Easing.InOutSine}
                    }
                }
                Image {anchors.fill:parent;source:root.s.assets+"glass"+pair.index+"1.png";mipmap:true}
            }
        }
    }
    Rectangle {
        visible:root.s.mode!==0;anchors.centerIn:parent
        property real fs:root.s.playing?Math.min(19,Math.max(12.5,root.s.size*.148)):Math.min(29,Math.max(15,root.s.size*.26))
        height:fs*1.77;width:root.s.playing?fs*4.70:height;radius:height/2
        color:root.s.playing?"#9412252e":"#7012252e"
        Text {anchors.centerIn:parent;text:root.s.label;font.pixelSize:parent.fs;font.weight:Font.DemiBold;color:"#fffdf5"}
    }
    Timer{id:leave;interval:600;onTriggered:root.over=false}
    MouseArea {
        anchors.fill:parent;hoverEnabled:true;acceptedButtons:Qt.LeftButton|Qt.RightButton
        property point down
        property bool dragging:false
        Accessible.role:Accessible.Button
        Accessible.name:root.s.playing?"End breath":"Breathe now"
        Accessible.onPressAction:host.command("toggle")
        onEntered:{leave.stop();if(!dragging)root.over=true}
        onExited:leave.restart()
        onPressed:mouse=>{
            if(mouse.button===Qt.RightButton){host.popup();return}
            down=mapToGlobal(mouse.x,mouse.y);dragging=false
            
        }
        onPositionChanged:mouse=>{
            if(!(mouse.buttons&Qt.LeftButton))return
            let p=mapToGlobal(mouse.x,mouse.y)
            let dx=p.x-down.x,dy=p.y-down.y
            if(dragging||dx*dx+dy*dy>=9){
                if(!dragging && root.s.wayland)host.dragWindow()
                dragging=true;root.over=false
                if(!root.s.wayland)host.moveBy(dx,dy)
                down=p
            }
        }
        onReleased:mouse=>{
            if(mouse.button===Qt.LeftButton && !dragging){root.over=false;host.command("toggle")}
            dragging=false
        }
        onWheel:event=>host.resizeOrb(root.s.size+(event.pixelDelta.y?event.pixelDelta.y*.32:event.angleDelta.y/30))
    }
    PinchHandler {
        target:null
        property real initial:92
        onActiveChanged:if(active) initial=root.s.size
        onActiveScaleChanged:if(active)host.resizeOrb(initial*activeScale)
    }
    Rectangle{
        x:102;y:Math.round(198+(root.s.above?-root.offset-36:root.offset));width:192;height:36
        visible:root.over;radius:18;color:"#f5112c2e";border.color:"#45ffffff"
        Row {
            anchors.centerIn:parent
            Repeater {
                model:["toggle","pause","settings"]
                Rectangle {
                    id: action
                    required property int index
                    required property string modelData
                    width:index===0?121:32;height:32;radius:16
                    color:button.containsMouse?"#25ffffff":"transparent"
                    Text { anchors.centerIn:parent; text:action.index===0?(root.s.playing?"■  End breath":"▶  Breathe now"):action.index===1?(root.s.paused?"▶":"Ⅱ"):"⚙";color:"#f4fcf8";font.pixelSize:action.index===2?17:13;font.weight:Font.DemiBold }
                    MouseArea {
                        id:button;anchors.fill:parent;hoverEnabled:true;cursorShape:Qt.PointingHandCursor
                        onEntered:leave.stop()
                        onExited:leave.restart()
                        onClicked:{root.over=false;host.command(action.modelData)}
                        Accessible.role:Accessible.Button
                        Accessible.name:action.modelData
                        Accessible.onPressAction:host.command(action.modelData)
                    }
                }
            }
        }
    }
}
