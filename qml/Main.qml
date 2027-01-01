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
    color: "#040a12"

    property int side: 1
    property int bottomTab: 0

    component Head: Text { color: "#6f8ec2"; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1.4; font.capitalization: Font.AllUppercase }

    Shortcut { sequence: "Space"; onActivated: app.paused = !app.paused }
    Shortcut { sequence: "Return"; onActivated: app.send() }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 10; spacing: 10

        // top bar
        RowLayout {
            Layout.fillWidth: true; spacing: 14
            Column {
                Text { text: app.s.title; color: "#eaf4ff"; font.pixelSize: 19; font.bold: true; font.letterSpacing: 3 }
                Text { text: app.s.subtitle; color: "#2de2e6"; font.pixelSize: 11 }
            }
            Item { Layout.fillWidth: true }
            Repeater {
                model: [["◉", "flows", "#2de2e6"], ["✉", "packets", "#ffbe3c"], ["▮", "queued", "#a078ff"], ["✕", "down", "#ff4c56"]]
                Row {
                    spacing: 5
                    Text { text: modelData[0]; color: modelData[2]; font.pixelSize: 15 }
                    Text { width: 30; text: app.counters[modelData[1]]; color: "#eaf4ff"; font.pixelSize: 15; font.bold: true }
                }
            }
            NSlider { width: 130; label: app.s.speed; from: 0.1; to: 3; step: 0.1; decimals: 1; value: app.speed; onMoved: (v) => app.speed = v }
            NButton { Layout.preferredWidth: 84; text: app.paused ? "▶ " + app.s.play : "❚❚ " + app.s.pause; onClicked: app.paused = !app.paused }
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
                        width: parent.width; spacing: 5
                        Head { text: app.s.transfer }
                        NSlider { width: parent.width; label: app.s.from; from: 1; to: Math.max(2, app.counters.nodes); value: app.src; onMoved: (v) => app.src = v }
                        NSlider { width: parent.width; label: app.s.to; from: 1; to: Math.max(2, app.counters.nodes); value: app.dst; onMoved: (v) => app.dst = v }
                        NSlider { width: parent.width; label: app.s.size; from: 500; to: 20000; step: 500; value: app.message; onMoved: (v) => app.message = v }
                        NSlider { width: parent.width; label: app.s.mtu; from: 80; to: 1500; step: 10; value: app.mtu; onMoved: (v) => app.mtu = v }
                        NSlider { width: parent.width; label: app.s.window; from: 1; to: 12; value: app.window; onMoved: (v) => app.window = v }
                        NSlider { width: parent.width; label: app.s.noise; from: 0; to: 40; value: app.errors; onMoved: (v) => app.errors = v }
                        Row {
                            spacing: 6
                            NButton { width: (left.width - 6) / 2; text: app.s.datagram; checked: app.mode === 0; onClicked: app.mode = 0 }
                            NButton { width: (left.width - 6) / 2; text: app.s.virtual; checked: app.mode === 1; onClicked: app.mode = 1 }
                        }
                        NButton { width: parent.width; implicitHeight: 38; solid: true; text: "▶  " + app.s.send; font.pixelSize: 14; onClicked: app.send() }
                        Head { text: app.s.metric; topPadding: 6 }
                        Row {
                            spacing: 4
                            Repeater {
                                model: [app.s.cost, app.s.hops, app.s.load]
                                NButton { width: (left.width - 8) / 3; text: modelData; font.pixelSize: 11; checked: app.metric === index; onClicked: app.metric = index }
                            }
                        }
                        Head { text: app.s.scenarios; topPadding: 4 }
                        Grid {
                            columns: 2; spacing: 6
                            property real cell: (left.width - 6) / 2
                            NButton { width: parent.cell; accent: "#a078ff"; text: app.s.traffic; checked: app.traffic; onClicked: app.traffic = !app.traffic }
                            NButton { width: parent.cell; accent: "#ff4c56"; text: app.s.chaos; checked: app.chaos; onClicked: app.chaos = !app.chaos }
                            NButton { width: parent.cell; accent: "#46f096"; text: app.s.learn; onClicked: app.relearn() }
                            NButton { width: parent.cell; accent: "#46f096"; text: app.s.explain; onClicked: app.explain() }
                            NButton { width: parent.cell; text: app.s.repair; onClicked: app.repair() }
                            NButton { width: parent.cell; text: app.s.stop; onClicked: app.stop() }
                        }
                    }
                }
            }

            // centre: the network
            Panel {
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                NetView { id: view; anchors.fill: parent; anchors.margins: 1; app: win.controller }
                Row {
                    x: 10; y: 10; spacing: 5
                    Repeater {
                        model: ["select", "addNode", "addLink", "cut", "erase"]
                        NButton { width: 92; text: app.s[modelData]; checked: app.tool === modelData; onClicked: app.tool = modelData }
                    }
                    NButton { width: 74; text: app.s.fit; onClicked: view.fit() }
                }
                Text {
                    anchors.left: parent.left; anchors.bottom: parent.bottom; anchors.margins: 10
                    text: app.s["hint_" + app.tool]; color: "#6f8ec2"; font.pixelSize: 11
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
                            model: [app.s.tableTab, app.s.log, app.s.history]
                            NButton { Layout.fillWidth: true; Layout.preferredWidth: 90; text: modelData; font.pixelSize: 11; checked: win.side === index; onClicked: win.side = index }
                        }
                    }
                    // routing table
                    ColumnLayout {
                        visible: win.side === 0; Layout.fillHeight: true; Layout.fillWidth: true
                        Text {
                            text: app.selectedNode ? app.s.table + " · " + app.selectedNode : app.s.pickRouter
                            color: "#2de2e6"; font.pixelSize: 12; font.bold: true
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
                                color: index % 2 ? "transparent" : "#14203a"
                                RowLayout {
                                    anchors.fill: parent; anchors.leftMargin: 4; anchors.rightMargin: 4
                                    Text { Layout.preferredWidth: 34; text: row.dst || ""; color: "#eaf4ff"; font.pixelSize: 11; font.bold: true }
                                    Text { Layout.fillWidth: true; text: row.path || ""; color: "#8ea6cf"; font.pixelSize: 11; elide: Text.ElideMiddle }
                                    Text { text: row.metric !== undefined ? row.metric : ""; color: "#ffbe3c"; font.pixelSize: 11 }
                                }
                            }
                        }
                    }
                    ListView {
                        visible: win.side === 1; Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                        model: app.log
                        delegate: Text {
                            width: ListView.view.width; text: modelData; wrapMode: Text.Wrap
                            color: "#a9bfe6"; font.pixelSize: 11; bottomPadding: 3
                        }
                    }
                    ColumnLayout {
                        visible: win.side === 2; Layout.fillHeight: true; Layout.fillWidth: true
                        ListView {
                            Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 6
                            model: app.history
                            delegate: Rectangle {
                                width: ListView.view.width; height: 58; radius: 8; color: "#14203a"
                                border.color: modelData.got === modelData.total ? "#2c8f68" : "#8f3a45"
                                Column {
                                    anchors.fill: parent; anchors.margins: 7; spacing: 2
                                    Text { color: "#eaf4ff"; font.pixelSize: 12; font.bold: true; text: "#" + modelData.id + "  " + modelData.src + " → " + modelData.dst + "  ·  " + (modelData.mode ? app.s.virtual : app.s.datagram) }
                                    Text { color: "#8ea6cf"; font.pixelSize: 11; text: app.s.time + ": " + modelData.time + "   " + app.s.got + ": " + modelData.got + "/" + modelData.total }
                                    Text { color: "#8ea6cf"; font.pixelSize: 11; text: app.s.service + ": " + modelData.service }
                                }
                            }
                        }
                        NButton { Layout.fillWidth: true; text: app.s["export"]; onClicked: app.exportCsv() }
                    }
                    Head { text: app.s.network }
                    NSlider { id: regions; Layout.fillWidth: true; label: app.s.regions; from: 1; to: 5; value: 3; onMoved: (v) => value = v }
                    NSlider { id: per; Layout.fillWidth: true; label: app.s.per; from: 4; to: 14; value: 9; onMoved: (v) => value = v }
                    NButton { Layout.fillWidth: true; text: "⟳ " + app.s.generate; onClicked: app.generate(regions.value, per.value) }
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
            }
            Repeater {
                model: win.bottomTab === 0 ? 4 : 5
                Panel {
                    Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 100
                    Chart {
                        anchors.fill: parent; anchors.margins: 2
                        property var spec: win.bottomTab === 0 ? win.liveSpec(index) : win.analysisSpec(index)
                        title: spec.title; a: spec.a || []; b: spec.b || []
                        nameA: spec.nameA || ""; nameB: spec.nameB || ""
                        labels: spec.labels || []; bars: spec.bars === true
                        colorA: spec.colorA || "#2de2e6"; colorB: spec.colorB || "#ff3d8e"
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
            { title: s.c_delay, a: d.delay, colorA: "#a078ff" },
            { title: s.c_fate, a: d.ok, b: d.lost, nameA: s.c_ok, nameB: s.c_lost, colorA: "#46f096", colorB: "#ff4c56" },
            { title: s.c_busy, a: d.busy, labels: d.busyNames, bars: true, colorA: "#ffbe3c" }
        ][i]
    }
    function analysisSpec(i) {
        const d = app.analysis, s = app.s
        const dg = s.datagram, vc = s.virtual
        return [
            { title: s.a_mtuOver, a: d.overDg, b: d.overVc, nameA: dg, nameB: vc, labels: d.mtu },
            { title: s.a_mtuCount, a: d.count, labels: d.mtu, colorA: "#ffbe3c" },
            { title: s.a_mtuTime, a: d.timeDg, b: d.timeVc, nameA: dg, nameB: vc, labels: d.mtu },
            { title: s.a_errTraffic, a: d.trafficDg, b: d.trafficVc, nameA: dg, nameB: vc, labels: d.err },
            { title: s.a_errGot, a: d.gotDg, b: d.gotVc, nameA: dg, nameB: vc, labels: d.err }
        ][i]
    }
}
