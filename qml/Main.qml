import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Sim

ApplicationWindow {
    id: win
    width: 1440; height: 860
    minimumWidth: 1180; minimumHeight: 760
    visible: true
    title: "Network Routing Simulator 2.0"
    color: Theme.background
    font.family: Theme.sans

    property int side: 1
    property int bottomTab: 0

    component Head: Text { color: Theme.foreground; font.family: Theme.sans; font.pixelSize: Theme.body; font.weight: Font.DemiBold }

    Shortcut { sequence: "Space"; enabled: !cmd.activeFocus; onActivated: app.paused = !app.paused }
    Shortcut { sequence: "Return"; enabled: !cmd.activeFocus; onActivated: app.send() }
    Shortcut { sequence: "."; enabled: !cmd.activeFocus; onActivated: app.step() }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 10; spacing: 10

        // top bar: name and the numbers that matter
        RowLayout {
            Layout.fillWidth: true; spacing: 8
            Rectangle {
                width: 40; height: 40; radius: 8; color: Theme.card; border.color: Theme.border
                Icon { anchors.centerIn: parent; name: "network"; width: 22; height: 22; color: Theme.accent }
            }
            Text { text: app.s.title; color: Theme.foreground; font.family: Theme.sans; font.pixelSize: Theme.display; font.weight: Font.DemiBold }
            Item { Layout.fillWidth: true }
            Repeater {
                model: [["flows", Theme.info], ["packets", Theme.warning], ["queued", Theme.violet], ["down", Theme.destructive]]
                delegate: Panel {
                    width: 112; height: 40
                    Rectangle { x: 0; y: 8; width: 3; height: 24; radius: 2; color: modelData[1] }
                    Column {
                        x: 12; anchors.verticalCenter: parent.verticalCenter
                        Text { text: app.s["k_" + modelData[0]]; color: Theme.mutedText; font.family: Theme.sans; font.pixelSize: 10 }
                        Text { text: app.counters[modelData[0]]; color: Theme.foreground; font.family: Theme.mono; font.pixelSize: Theme.title; font.bold: true }
                    }
                }
            }
            Item { width: 6 }
            NSlider { Layout.preferredWidth: 130; label: app.s.speed; from: 0.1; to: 3; step: 0.1; decimals: 1; value: app.speed; onMoved: (v) => app.speed = v }
            NButton { Layout.preferredWidth: 88; glyph: app.paused ? "play" : "pause"; text: app.paused ? app.s.play : app.s.pause; onClicked: app.paused = !app.paused }
            Row {
                spacing: 4
                Repeater {
                    model: ["EN", "RU", "UK", "EL"]
                    NButton { width: 34; text: modelData; checked: app.lang === index; onClicked: app.lang = index }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 10

            // left: what to send and what to break
            Panel {
                Layout.preferredWidth: 270; Layout.fillHeight: true
                Flickable {
                    anchors.fill: parent; anchors.margins: 12; clip: true
                    contentHeight: left.height
                    Column {
                        id: left
                        width: parent.width; spacing: 3
                        Head { text: app.s.transfer }
                        NCombo { width: parent.width; label: app.s.from; model: app.devices; current: app.srcIndex; onPicked: (i) => app.srcIndex = i }
                        NCombo { width: parent.width; label: app.s.to; model: app.devices; current: app.dstIndex; onPicked: (i) => app.dstIndex = i }
                        NSlider { width: parent.width; label: app.s.size; from: 500; to: 20000; step: 500; value: app.message; onMoved: (v) => app.message = v }
                        NSlider { width: parent.width; label: app.s.mtu; from: 80; to: 1500; step: 10; value: app.mtu; onMoved: (v) => app.mtu = v }
                        NSlider { width: parent.width; label: app.s.window; from: 1; to: 12; value: app.window; onMoved: (v) => app.window = v }
                        NSlider { width: parent.width; label: app.s.noise; from: 0; to: 40; value: app.errors; onMoved: (v) => app.errors = v }
                        Row {
                            spacing: 6
                            NButton { implicitHeight: 28; width: (left.width - 6) / 2; text: app.s.datagram; checked: app.mode === 0; onClicked: app.mode = 0 }
                            NButton { implicitHeight: 28; width: (left.width - 6) / 2; text: app.s.virtual; checked: app.mode === 1; onClicked: app.mode = 1 }
                        }
                        NButton { width: parent.width; implicitHeight: 34; solid: true; glyph: "send"; text: app.s.send; font.pixelSize: 14; font.weight: Font.DemiBold; onClicked: app.send() }
                        Head { text: app.s.protocol; topPadding: 4 }
                        RowLayout {
                            width: parent.width; spacing: 4
                            NButton { implicitHeight: 28; Layout.fillWidth: true; Layout.preferredWidth: 60; text: "OSPF"; checked: app.protocol === 0; onClicked: app.protocol = 0 }
                            NButton { implicitHeight: 28; Layout.fillWidth: true; Layout.preferredWidth: 60; text: "RIP"; checked: app.protocol === 1; onClicked: app.protocol = 1 }
                        }
                        Head { text: app.s.metric; visible: app.protocol === 0 }
                        RowLayout {
                            width: parent.width; spacing: 4
                            visible: app.protocol === 0
                            Repeater {
                                model: [app.s.cost, app.s.hops, app.s.load]
                                NButton { implicitHeight: 28; Layout.fillWidth: true; Layout.preferredWidth: 60; text: modelData; font.pixelSize: 11; checked: app.metric === index; onClicked: app.metric = index }
                            }
                        }
                        Head { text: app.s.scenarios; topPadding: 2 }
                        Grid {
                            columns: 2; spacing: 4
                            property real cell: (left.width - 6) / 2
                            NButton { implicitHeight: 28; width: parent.cell; glyph: "traffic"; text: app.s.traffic; checked: app.traffic; onClicked: app.traffic = !app.traffic }
                            NButton { implicitHeight: 28; width: parent.cell; accent: Theme.destructive; glyph: "chaos"; text: app.s.chaos; checked: app.chaos; onClicked: app.chaos = !app.chaos }
                            NButton { implicitHeight: 28; width: parent.cell; glyph: "learn"; text: app.s.learn; onClicked: app.relearn() }
                            NButton { implicitHeight: 28; width: parent.cell; glyph: "explain"; text: app.s.explain; enabled: app.protocol === 0; opacity: enabled ? 1 : 0.4; onClicked: app.explain() }
                            NButton { implicitHeight: 28; width: parent.cell; glyph: "repair"; text: app.s.repair; onClicked: app.repair() }
                            NButton { implicitHeight: 28; width: parent.cell; glyph: "stop"; text: app.s.stop; onClicked: app.stop() }
                        }
                    }
                }
            }

            // centre: the network
            Panel {
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                NetView { id: view; anchors.fill: parent; anchors.margins: 1; app: win.controller }
                Panel {
                    x: 10; y: 10; width: tools.width + 8; height: 40; color: Theme.background
                    Row {
                        id: tools
                        x: 4; y: 4; spacing: 4
                        Repeater {
                            model: ["select", "addNode", "addSwitch", "addPc", "addServer", "addLink", "cut", "erase"]
                            NButton { width: index === 0 || index > 4 ? 88 : 86; glyph: modelData; text: app.s[modelData]; checked: app.tool === modelData; onClicked: app.tool = modelData }
                        }
                        NButton { width: 40; glyph: "fit"; visible: false; text: app.s.fit; onClicked: view.fit() }
                    }
                }
                Text {
                    anchors.left: parent.left; anchors.bottom: parent.bottom; anchors.margins: 10
                    text: app.s["hint_" + app.tool] || app.s.hint_device; width: parent.width - 520; elide: Text.ElideRight; color: Theme.mutedText; font.family: Theme.sans; font.pixelSize: Theme.small
                }
                Row {
                    x: 10; y: 56; spacing: 4
                    NButton { implicitHeight: 26; text: app.s.t_zones; checked: app.zones; onClicked: app.zones = !app.zones }
                    NButton { implicitHeight: 26; text: app.s.t_ip; checked: app.addresses; onClicked: app.addresses = !app.addresses }
                    NButton { implicitHeight: 26; glyph: "fit"; text: app.s.fit; onClicked: view.fit() }
                }
                Panel {
                    id: inspector
                    visible: app.packet.uid !== undefined
                    anchors.right: parent.right; anchors.top: parent.top; anchors.rightMargin: 10; anchors.topMargin: 58
                    width: 268; height: Math.min(parent.height - 100, layers.implicitHeight + 52)
                    color: "#f20a1326"; border.color: Theme.accent
                    MouseArea { anchors.fill: parent; onWheel: (w) => w.accepted = false }
                    Text { x: 12; y: 10; text: app.packet.title || ""; color: Theme.accent; font.family: Theme.mono; font.pixelSize: Theme.title; font.bold: true }
                    NButton { anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 6; width: 28; implicitHeight: 26; text: "✕"; Accessible.name: app.s.close; onClicked: app.closePacket() }
                    Flickable {
                        anchors.fill: parent; anchors.topMargin: 40; anchors.margins: 10; clip: true
                        contentHeight: layers.implicitHeight
                        Column {
                            id: layers
                            width: parent.width; spacing: 6
                            Repeater {
                                model: app.packet.layers || []
                                Rectangle {
                                    width: layers.width; height: rows.implicitHeight + 12; radius: 6
                                    color: Theme.muted
                                    Rectangle { x: 0; y: 6; width: 3; height: parent.height - 12; color: [Theme.info, Theme.violet, Theme.warning, Theme.good][index % 4] }
                                    Column {
                                        id: rows
                                        x: 10; y: 6; width: parent.width - 16
                                        Text { text: modelData.name; color: Theme.foreground; font.family: Theme.sans; font.pixelSize: Theme.body; font.weight: Font.DemiBold }
                                        Repeater {
                                            model: modelData.rows
                                            Item {
                                                width: rows.width; height: 15
                                                Text { text: modelData[0]; color: Theme.mutedText; font.family: Theme.mono; font.pixelSize: 10 }
                                                Text { anchors.right: parent.right; text: modelData[1]; color: Theme.foreground; font.family: Theme.mono; font.pixelSize: 10 }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                // what the moving shapes mean
                Row {
                    visible: app.selectedLink === 0
                    anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: 10
                    spacing: 12
                    Repeater {
                        model: [["legend_data", Theme.warning, 14, 10, 2, 0], ["legend_ack", Theme.good, 8, 8, 4, 0],
                                ["legend_ctl", Theme.violet, 8, 8, 1, 45], ["legend_ping", Theme.accent, 8, 8, 4, 0], ["legend_lsa", "transparent", 9, 9, 5, 0]]
                        Row {
                            spacing: 5
                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: modelData[2]; height: modelData[3]; radius: modelData[4]; rotation: modelData[5]
                                color: modelData[1]; border.color: Theme.good; border.width: index === 4 ? 2 : 0
                            }
                            Text { text: app.s[modelData[0]]; color: Theme.mutedText; font.family: Theme.sans; font.pixelSize: Theme.small }
                        }
                    }
                }
                Panel {
                    visible: app.selectedLink > 0
                    anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: 10
                    width: 190; height: 88
                    Column {
                        anchors.fill: parent; anchors.margins: 10; spacing: 6
                        NSlider { width: parent.width; label: app.s.weight + "  " + (app.linkInfo.a || "") + "–" + (app.linkInfo.b || ""); from: 1; to: 40; value: app.linkInfo.weight || 1; onMoved: (v) => app.setLinkWeight(v) }
                        NButton { width: parent.width; text: app.s.half; checked: app.linkInfo.half === true; onClicked: app.setLinkHalf(!app.linkInfo.half) }
                    }
                }
            }

            // right: table, log, results
            Panel {
                Layout.preferredWidth: 310; Layout.fillHeight: true
                ColumnLayout {
                    anchors.fill: parent; anchors.margins: 10; spacing: 8
                    RowLayout {
                        spacing: 4
                        Repeater {
                            model: [app.s.tableTab, app.s.console, app.s.log, app.s.history]
                            NButton { Layout.fillWidth: true; Layout.preferredWidth: 80; text: modelData; font.pixelSize: 11; checked: win.side === index; onClicked: win.side = index }
                        }
                    }
                    // routing table
                    ColumnLayout {
                        visible: win.side === 0; Layout.fillHeight: true; Layout.fillWidth: true
                        Text {
                            text: app.selectedNode ? app.s.table + " · " + app.selectedNode : app.s.pickRouter
                            color: Theme.info; font.pixelSize: 12; font.bold: true
                        }
                        RowLayout {
                            visible: app.selectedNode > 0
                            Head { text: app.s.dst; Layout.preferredWidth: 38 }
                            Head { text: app.s.path; Layout.fillWidth: true }
                            Head { text: app.s.metricCol }
                        }
                        ListView {
                            Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                            model: app.table.length
                            delegate: Rectangle {
                                property var row: app.table[index] || ({})
                                width: ListView.view.width; height: 21; radius: 4
                                color: index % 2 ? "transparent" : Theme.muted
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 4; anchors.rightMargin: 4
                                    Text { Layout.preferredWidth: 34; text: row.dst || ""; color: Theme.foreground; font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
                                    Text { Layout.fillWidth: true; text: row.path || ""; color: Theme.mutedText; font.pixelSize: 11; elide: Text.ElideMiddle }
                                    Text { text: row.metric !== undefined ? row.metric : ""; color: Theme.warning; font.pixelSize: 11 }
                                }
                            }
                        }
                    }
                    ColumnLayout {
                        visible: win.side === 1; Layout.fillWidth: true; Layout.fillHeight: true; spacing: 6
                        Rectangle {
                            Layout.fillWidth: true; Layout.fillHeight: true; radius: 6; color: "#02060c"; border.color: Theme.border
                            ListView {
                                id: term
                                anchors.fill: parent; anchors.margins: 6; clip: true
                                model: app.console
                                onCountChanged: positionViewAtEnd()
                                delegate: Text {
                                    width: term.width; text: modelData; wrapMode: Text.WrapAnywhere; textFormat: Text.PlainText
                                    color: /^[A-Z]+[0-9]+[#>] /.test(modelData) ? Theme.accent : Theme.good
                                    font.family: Theme.mono; font.pixelSize: 10
                                }
                            }
                            Text {
                                visible: app.console.length === 0
                                anchors.fill: parent; anchors.margins: 10; wrapMode: Text.Wrap
                                text: app.s.console_hint; color: Theme.mutedText; font.family: Theme.sans; font.pixelSize: Theme.small
                            }
                        }
                        RowLayout {
                            Text { text: app.prompt; color: Theme.accent; font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
                            TextField {
                                id: cmd
                                Layout.fillWidth: true; implicitHeight: 28
                                color: Theme.foreground; font.family: Theme.mono; font.pixelSize: 11
                                placeholderText: "ping PC3"; placeholderTextColor: Theme.mutedText
                                selectByMouse: true
                                property var past: []
                                property int at: 0
                                background: Rectangle { radius: 6; color: Theme.muted; border.color: cmd.activeFocus ? Theme.accent : Theme.border }
                                onAccepted: { if (text.trim() !== "") { past.push(text); at = past.length; app.command(text) } text = "" }
                                Keys.onUpPressed: if (at > 0) text = past[--at]
                                Keys.onDownPressed: text = at < past.length - 1 ? past[++at] : ""
                            }
                        }
                        Flow {
                            Layout.fillWidth: true; spacing: 4
                            Repeater {
                                model: ["ping", "traceroute", "show ip route", "show ip interface", "help"]
                                NButton {
                                    implicitHeight: 24; text: modelData; font.family: Theme.mono; font.pixelSize: 10
                                    onClicked: app.command(index < 2 ? modelData + " " + app.devices[app.dstIndex].split(" ")[0] : modelData)
                                }
                            }
                        }
                    }
                    ListView {
                        visible: win.side === 2; Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                        model: app.log
                        delegate: Text {
                            width: ListView.view.width; text: modelData; wrapMode: Text.Wrap
                            color: Theme.mutedText; font.pixelSize: 11; bottomPadding: 3
                        }
                    }
                    ColumnLayout {
                        visible: win.side === 3; Layout.fillHeight: true; Layout.fillWidth: true
                        ListView {
                            Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 6
                            model: app.history
                            delegate: Rectangle {
                                width: ListView.view.width; height: 58; radius: 8; color: Theme.muted
                                border.color: modelData.got === modelData.total ? Theme.accent : Theme.destructive
                                Column {
                                    anchors.fill: parent; anchors.margins: 7; spacing: 2
                                    Text { color: Theme.foreground; font.pixelSize: 12; font.bold: true; text: "#" + modelData.id + "  " + modelData.src + " → " + modelData.dst + "  ·  " + (modelData.mode ? app.s.virtual : app.s.datagram) }
                                    Text { color: Theme.mutedText; font.pixelSize: 11; text: app.s.time + ": " + modelData.time + "   " + app.s.got + ": " + modelData.got + "/" + modelData.total }
                                    Text { color: Theme.mutedText; font.pixelSize: 11; text: app.s.service + ": " + modelData.service }
                                }
                            }
                        }
                        NButton { Layout.fillWidth: true; text: app.s["export"]; onClicked: app.exportCsv() }
                    }
                    Head { text: app.s.network }
                    NSlider { id: regions; Layout.fillWidth: true; label: app.s.regions; from: 1; to: 5; value: 3; onMoved: (v) => value = v }
                    NSlider { id: per; Layout.fillWidth: true; label: app.s.per; from: 4; to: 14; value: 9; onMoved: (v) => value = v }
                    NButton { Layout.fillWidth: true; glyph: "network"; text: app.s.generate; onClicked: app.generate(regions.value, per.value) }
                    RowLayout {
                        NButton { Layout.fillWidth: true; text: app.s.save; onClicked: app.save() }
                        NButton { Layout.fillWidth: true; text: app.s.open; onClicked: app.open() }
                    }
                }
            }
        }

        // bottom: charts
        RowLayout {
            Layout.fillWidth: true; Layout.preferredHeight: 196; Layout.maximumHeight: 196; spacing: 10
            Column {
                Layout.preferredWidth: 92; spacing: 6
                NButton { width: 92; text: app.s.live; checked: win.bottomTab === 0; onClicked: win.bottomTab = 0 }
                NButton { width: 92; text: app.s.analysis; checked: win.bottomTab === 1; onClicked: win.bottomTab = 1 }
                NButton { width: 92; text: "RIP / OSPF"; checked: win.bottomTab === 2; onClicked: { win.bottomTab = 2; app.runCompare() } }
            }
            Repeater {
                model: win.bottomTab === 0 ? 4 : 5
                Panel {
                    Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 100
                    Chart {
                        anchors.fill: parent; anchors.margins: 2
                        property var spec: win.bottomTab === 0 ? win.liveSpec(index) : win.bottomTab === 1 ? win.analysisSpec(index) : win.compareSpec(index)
                        pair: spec.pair === true
                        title: spec.title; a: spec.a || []; b: spec.b || []
                        nameA: spec.nameA || ""; nameB: spec.nameB || ""
                        labels: spec.labels || []; bars: spec.bars === true
                        colorA: spec.colorA || Theme.info; colorB: spec.colorB || Theme.rose
                    }
                }
            }
        }
    }

    property var controller: app

    function liveSpec(i) {
        const d = app.live, s = app.s
        return [
            { title: s.c_speed, a: d.useful, b: d.overhead, nameA: s.c_data, nameB: s.c_over },
            { title: s.c_delay, a: d.delay, colorA: Theme.violet },
            { title: s.c_fate, a: d.ok, b: d.lost, nameA: s.c_ok, nameB: s.c_lost, colorA: Theme.accent, colorB: Theme.destructive },
            { title: s.c_busy, a: d.busy, labels: d.busyNames, bars: true, colorA: Theme.warning }
        ][i]
    }
    function compareSpec(i) {
        const d = app.compare, s = app.s
        const title = [s.v_cold, s.v_cut, s.v_bytes, s.v_cost, s.v_hops][i]
        const key = ["cold", "cut", "bytes", "cost", "hops"][i]
        return { title: title, a: d[key], labels: ["OSPF", "RIP"], bars: true, pair: true, colorA: Theme.accent, colorB: Theme.rose }
    }
    function analysisSpec(i) {
        const d = app.analysis, s = app.s
        const dg = s.datagram, vc = s.virtual
        return [
            { title: s.a_mtuOver, a: d.overDg, b: d.overVc, nameA: dg, nameB: vc, labels: d.mtu },
            { title: s.a_mtuCount, a: d.count, labels: d.mtu, colorA: Theme.warning },
            { title: s.a_mtuTime, a: d.timeDg, b: d.timeVc, nameA: dg, nameB: vc, labels: d.mtu },
            { title: s.a_errTraffic, a: d.trafficDg, b: d.trafficVc, nameA: dg, nameB: vc, labels: d.err },
            { title: s.a_errGot, a: d.gotDg, b: d.gotVc, nameA: dg, nameB: vc, labels: d.err }
        ][i]
    }
}
