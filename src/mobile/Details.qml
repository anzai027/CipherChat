import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

Rectangle {
    id:details
    objectName:"mobileDetails"
    readonly property var ui:ApplicationWindow.window
    readonly property var t:ui.colors
    readonly property string page:ui.page
    readonly property bool group:chat.groupSelected
    readonly property var peer:group ? chat.group : chat.contact
    readonly property string member:chat.peer
    readonly property bool owner:group && peer.role==="owner"
    readonly property bool editor:owner || (group && peer.role==="admin")
    readonly property string identity:group ? "g/"+chat.peer : "p/"+chat.peer
    property string picture
    property string number
    property string target
    property string result
    property var available: []
    property var chosen: []
    property int minutes: guard.minutes
    property int level: phone.level()
    function reveal(item) {
        if (!item || !item.activeFocus || !item.mapToItem || (phone.available===0 && details.ui.inset===0)) return
        const y=item.mapToItem(scroll.contentItem,0,0).y
        if (y+item.height+18>scroll.contentY+scroll.height)
            scroll.contentY=Math.max(0,Math.min(scroll.contentHeight-scroll.height,y+item.height+18-scroll.height))
        else if(y<scroll.contentY) scroll.contentY=Math.max(0,y-10)
    }
    Timer { id:adjust;interval:0;onTriggered:details.reveal(details.ui.activeFocusItem) }
    Connections {
        target:details.ui
        function onActiveFocusItemChanged() { adjust.restart() }
    }
    color:t.canvas
    function open() {
        picture="";result="";number="";target=""
        if (page==="security") chat.audit()
        if (page==="verify") { target=chat.peer; code() }
        if (["invite","create"].includes(page)) {
            chosen=[];available=[]
            chat.prepareGroup()
        }
        scroll.contentY=0
    }
    function code() {
        if (!chat.contactsReady || ui.archived || target!==chat.peer || !chat.number || chat.trust==="changed") {
            picture="";number="";result=""
            return
        }
        if (number===chat.number) return
        picture="";result=""
        number=chat.number
        chat.fingerprint(target,number)
    }
    function memberAction(person) {
        if (!person || person.account===chat.profile.account) return
        const id=person.account
        const name=(person.name || person.username || "成员")+(person.username?" @"+person.username:"")
        const room=chat.peer
        function update(op,verb) {
            ui.ask(verb+"？","请确认对「"+name+"」执行此操作。",verb,()=>{
                if (chat.peer===room && chat.groupSelected) chat.groupAction(op,id)
            },op!=="promote")
        }
        let entries=[]
        if (person.invited && editor) entries.push(["x","撤回邀请",()=>update("cancel","撤回邀请"),true])
        if (!person.invited && chat.groupFriends.some(item=>item.account===id)) entries.push(["user-round","查看联系人",()=>{ui.talk(id,false);ui.navigate("info")}])
        if (!person.invited && owner) {
            if (person.role==="member") entries.push(["users","设为管理员",()=>update("promote","设为管理员")])
            if (person.role==="admin") entries.push(["users","撤销管理员",()=>update("demote","撤销管理员")])
            if (person.trust==="changed") entries.push(["sync","更新已核验设备",()=>update("replace","更新设备")])
            entries.push(["user-round","转让群主",()=>update("transfer","转让群主"),true])
        }
        if (!person.invited && (owner || (editor && person.role==="member"))) entries.push(["minus","移出群聊",()=>update("remove","移出群聊"),true])
        if (entries.length) ui.menu(entries,name)
    }
    function contactAction(op,verb) {
        const id=chat.peer
        const name=ui.recipient+(chat.contact.username?" @"+chat.contact.username:"")
        ui.ask(verb+"？","对「"+name+"」执行此操作。",verb,()=>{if (chat.peer===id) {chat.relate(id,op);ui.home("people")}})
    }
    Component.onCompleted:open()
    onPageChanged:if (scroll) open()
    Connections {
        target:chat
        function onChanged() { if(details.page==="verify") details.code() }
        function onCandidates(accounts) { details.available=accounts }
        function onCodeReady(id,digits,image) {
            if (id===details.target && digits===details.number) details.picture=image
        }
        function onCompared(id,digits,ok) {
            if(id===details.target && digits===details.number) details.result=ok?"核验成功":"核验失败，请确认图片来自对方的独立渠道"
        }
    }
    ColumnLayout {
        anchors.fill:parent;spacing:0
        Rectangle {
            Layout.fillWidth:true;implicitHeight:62;color:details.t.panel
            RowLayout {
                anchors.fill:parent;anchors.margins:6;spacing:8
                Hit { symbol:"back";label:"返回";onClicked:details.ui.pop() }
                Ink {
                    Layout.fillWidth:true;bold:true;size:19
                    text:({info:details.group?"群聊信息":"联系人资料",verify:"核验身份",security:"安全中心",
                        profile:"个人资料",password:"修改密码",lock:"应用锁",search:"查找聊天记录",notifications:"通知隐私",
                        wallpaper:"聊天壁纸",create:"创建群聊",invite:"邀请好友",edit:"编辑群资料",receipt:"消息详情"})[details.page]||""
                }
            }
        }
        Flickable {
            id:scroll
            onHeightChanged:adjust.restart()
            Layout.fillWidth:true;Layout.fillHeight:true
            clip:true;contentHeight:body.implicitHeight+52
            boundsBehavior:Flickable.StopAtBounds
            ScrollBar.vertical:ScrollBar {}
            ColumnLayout {
                id:body
                width:Math.min(550,parent.width-32);anchors.horizontalCenter:parent.horizontalCenter
                y:20;spacing:14
                Route {
                    Layout.fillWidth:true
                    sourceComponent:({
                        info:info,verify:verify,security:security,profile:profile,password:password,lock:lock,
                        search:search,notifications:notifications,wallpaper:wallpaper,create:groupEdit,
                        invite:groupEdit,edit:groupEdit,receipt:receipt
                    })[details.page] || null
                }
            }
        }
    }
    component Paragraph: Ink {
        Layout.fillWidth:true;wrapMode:Text.Wrap;size:14;color:details.t.muted;elide:Text.ElideNone
    }
    component MenuRow: ChoiceRow { Layout.fillWidth:true;leftPadding:8;rightPadding:6;arrow:!danger }
    component Title: Ink { Layout.fillWidth:true;size:18;bold:true;wrapMode:Text.Wrap }
    component Lookup: Field {
        id:lookup
        property var people: []
        readonly property string query:text.trim().toLowerCase()
        readonly property var hits:query ? people.filter(person=>{
            const user=(person.username||"").toLowerCase()
            return query.startsWith("@") ? user.includes(query.slice(1)) :
                user.includes(query) || (person.name||"").toLowerCase().includes(query)
        }) : people
        Layout.fillWidth:true;symbol:"search";rightPadding:clearer.visible?50:14
        inputMethodHints:Qt.ImhNoFullscreen | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
        onAccepted:details.ui.blur()
        Hit { id:clearer;anchors.right:parent.right;anchors.verticalCenter:parent.verticalCenter
            symbol:"x";label:"清空搜索";visible:!!lookup.text;onClicked:{lookup.clear();details.ui.blur()} }
    }
    component Portrait: ColumnLayout {
        id:photo
        property string key
        property string name
        property string badge
        property bool group:false
        property string subtitle
        Layout.fillWidth:true;spacing:12
        Avatar { visible:!photo.group;Layout.alignment:Qt.AlignHCenter;t:details.t;implicitWidth:92;name:photo.name;glyph:photo.badge;key:photo.key;online:details.page==="info" && !!chat.contact.online;rim:details.t.canvas }
        GroupAvatar { visible:photo.group;Layout.alignment:Qt.AlignHCenter;t:details.t;implicitWidth:92;name:photo.name;glyph:photo.badge;key:photo.key;faces:chat.group.faces||[] }
        Title { text:photo.name;horizontalAlignment:Text.AlignHCenter }
        Paragraph { visible:!!text;horizontalAlignment:Text.AlignHCenter;text:photo.subtitle }
        Hit {
            Layout.alignment:Qt.AlignHCenter;soft:true;text:"本机头像";symbol:"photo"
            onClicked:{
                const key=photo.key
                details.ui.menu([["photo","选择本机照片",()=>phone.choose("portrait",key)],["minus","还原头像",()=>chat.art.replace(key,"")]])
            }
        }
    }
    Component {
        id:info
        ColumnLayout {
            spacing:8
            Portrait {
                name:details.ui.recipient;key:details.identity;badge:details.peer.avatar||"";group:details.group
                subtitle:details.group?(chat.group.dissolved?"群聊已解散":(chat.group.members||[]).length+" 位成员"):details.ui.archived?"已非好友，仅显示本机记录":"@"+(chat.contact.username||"")+"  ·  "+(chat.contact.online?"在线":"离线")
            }
            Paragraph { visible:!!text && !details.group;text:chat.contact.bio||"";horizontalAlignment:Text.AlignHCenter }
            Rectangle { color:details.t.line;implicitHeight:1;Layout.fillWidth:true;Layout.topMargin:6 }
            MenuRow { symbol:"search";text:"查找聊天记录";onClicked:details.ui.navigate("search") }
            MenuRow { visible:!details.group && !details.ui.archived;symbol:"shield-check";text:chat.trust==="changed"?"设备身份已变化":"安全号码与二维码";danger:chat.trust==="changed";tail:chat.trust==="verified"?"已核验":"待确认";onClicked:details.ui.navigate("verify") }
            MenuRow { symbol:details.peer.pinned?"unpin":"pin";text:details.peer.pinned?"取消置顶":"置顶";onClicked:chat.settings(!details.peer.pinned,!!details.peer.muted) }
            MenuRow { symbol:"bell-off";text:details.peer.muted?"取消静音":"静音";onClicked:chat.settings(!!details.peer.pinned,!details.peer.muted) }
            MenuRow { visible:details.editor;symbol:"square-pen";text:"编辑群资料";onClicked:details.ui.navigate("edit") }
            MenuRow { visible:details.editor;symbol:"plus";text:"邀请好友";onClicked:details.ui.navigate("invite") }
            MenuRow { visible:details.group;symbol:"sync";text:"同步成员";onClicked:chat.groupAction("sync") }
            Lookup {
                id:members
                people:details.group ? (chat.group.members||[]).concat(chat.group.pending||[]) : []
                visible:details.group && (people.length>=3 || !!text)
                placeholderText:"搜索群成员"
            }
            Paragraph { visible:members.visible && !members.hits.length;text:"没有找到匹配的成员" }
            Repeater {
                model:members.hits
                delegate:MenuRow {
                    required property var modelData
                    text:modelData.name||modelData.username||"群成员";face:"p/"+modelData.account;badge:modelData.avatar||""
                    detail:(modelData.username?"@"+modelData.username+"  ·  ":"")+
                        (modelData.invited?"等待接受邀请":modelData.account===chat.profile.account?"我":modelData.trust==="changed"?"设备已变化":modelData.trust==="verified"?"已核验":"未核验")
                    tail:modelData.role==="owner"?"群主":modelData.role==="admin"?"管理员":""
                    onClicked:details.memberAction(modelData)
                }
            }
            Rectangle { color:details.t.line;implicitHeight:1;Layout.fillWidth:true }
            MenuRow { danger:true;symbol:"trash";text:"清空本机聊天记录";onClicked:details.ui.ask("清空聊天记录？","待发送的消息仍会保留。","清空",()=>chat.clearHistory()) }
            MenuRow { visible:!details.group && !details.ui.archived;danger:true;symbol:"minus";text:"移除好友";onClicked:details.contactAction("remove",text) }
            MenuRow { visible:!details.group && !details.ui.archived;danger:true;symbol:"invalid";text:"加入黑名单";onClicked:details.contactAction("block",text) }
            MenuRow { visible:details.group && !!chat.group.joined;danger:true;symbol:"exit";text:details.owner?"解散群聊":"退出群聊"
                onClicked:{
                    const op=details.owner?"dissolve":"leave"
                    const target=chat.peer
                    details.ui.ask(text+"？",details.owner?"所有成员都将无法继续发送消息。":"退出后需要邀请才能再次加入。",text,()=>{if(chat.peer===target)chat.groupAction(op)})
                }
            }
        }
    }
    Component {
        id:verify
        ColumnLayout {
            spacing:16
            Title { text:"与 "+details.ui.recipient+" 核对身份" }
            Paragraph { visible:!!text;text:details.ui.handle(chat.contact);horizontalAlignment:Text.AlignHCenter }
            Paragraph { text:"请当面或通过其他可信渠道逐组核对号码。不要把本次聊天收到的截图当作独立凭据。" }
            Paragraph { visible:chat.trust==="changed";text:"对方的设备身份发生变化，发送已暂停。确认是本人更换设备后才能更新。";color:details.t.danger }
            Hit { visible:chat.trust==="changed";text:"检查设备更换";Layout.fillWidth:true;onClicked:{
                const id=details.target
                details.ui.ask("确认对方已更换设备？","旧密文将作废。更新后仍需重新核对安全号码。","确认更换",()=>chat.replaceContact(id))
            }}
            Hit { visible:chat.trust==="new";text:"信任此设备";Layout.fillWidth:true;onClicked:chat.accept() }
            Rectangle {
                Layout.alignment:Qt.AlignHCenter;Layout.preferredWidth:Math.min(246,body.width)
                Layout.preferredHeight:width;visible:!!matrix.source.toString()
                radius:18;color:"white";border.color:details.t.line
                Image { id:matrix;anchors.fill:parent;anchors.margins:10;source:chat.trust==="changed"?"":details.picture;smooth:false;cache:false }
            }
            Ink {
                visible:chat.trust!=="changed" && !!details.number;Layout.fillWidth:true
                text:details.number ? details.number.match(/.{1,20}/g).map(line=>line.match(/.{1,5}/g).join("  ")).join("\n"):""
                size:18;bold:true;wrapMode:Text.Wrap;horizontalAlignment:Text.AlignHCenter;lineHeight:1.4
                color:details.t.accent;font.letterSpacing:0.35
            }
            Paragraph { text:details.result || (chat.trust==="verified"?"身份已核验":"");visible:!!text;horizontalAlignment:Text.AlignHCenter;color:details.result.startsWith("核验失败")?details.t.danger:details.t.accent }
            Hit { Layout.fillWidth:true;solid:true;text:"安全号码完全一致";visible:!!details.number && chat.trust!=="verified" && chat.trust!=="changed"
                onClicked:{
                    const id=details.target, digits=details.number
                    details.ui.ask("已逐组核对所有数字？","只有对方在独立渠道展示的安全号码完全相同，才可确认。","确认一致",()=>{if (chat.peer===id && digits===chat.number) chat.verify(digits)},false)
                }
            }
            Hit { Layout.fillWidth:true;soft:true;text:"从图片核对二维码";visible:!!details.number && chat.trust!=="changed"
                onClicked:details.ui.ask("二维码来自独立渠道？","仅选择由对方当面展示或经可信渠道发送的图片。","选择图片",()=>phone.choose("qr",details.target),false)
            }
        }
    }
    Component {
        id:receipt
        ColumnLayout {
            spacing:14
            Rectangle {
                Layout.fillWidth:true;implicitHeight:summary.implicitHeight+36;radius:22;color:details.t.wash
                RowLayout {
                    id:summary;anchors.fill:parent;anchors.margins:18;spacing:14
                    Avatar { visible:!details.group;implicitWidth:50;t:details.t;key:details.identity;name:details.ui.recipient;glyph:details.peer.avatar||"";rim:details.t.wash }
                    GroupAvatar { visible:details.group;implicitWidth:50;t:details.t;key:details.identity;name:details.ui.recipient;glyph:details.peer.avatar||"";faces:chat.group.faces||[] }
                    ColumnLayout {
                        Layout.fillWidth:true;spacing:3
                        Ink { text:details.ui.recipient;Layout.fillWidth:true;size:18;bold:true }
                        Ink { text:details.group?"群聊":details.ui.archived?"已非好友":"@"+(chat.contact.username||"");Layout.fillWidth:true;size:13;color:details.t.accent }
                    }
                }
            }
            MenuRow {
                text:chat.messageInfo.file?"附件消息":"消息";detail:chat.messageInfo.sent||""
                symbol:chat.messageInfo.file?"paperclip":"message-circle";arrow:false
            }
            RowLayout {
                Layout.fillWidth:true;Layout.leftMargin:8;spacing:12
                MessageStatus {
                    id:indicator;t:details.t;mark:chat.messageInfo.mark||"unknown";interactive:false;group:details.group
                }
                Title { text:indicator.mark==="saved"?"服务器已接收":indicator.label;color:indicator.trouble?details.t.danger:details.t.accent }
            }
            Rectangle { Layout.fillWidth:true;implicitHeight:1;color:details.t.line;visible:details.group }
            Repeater {
                model:chat.targetDetails
                delegate:MenuRow {
                    required property var modelData
                    face:"p/"+modelData.account;text:modelData.name||"群成员";badge:modelData.avatar||""
                    tail:modelData.progress===3?"已读":modelData.progress===2?"已送达":modelData.state||"待确认"
                    arrow:details.ui.writable && (modelData.progress===0 || modelData.progress===1)
                    detail:[modelData.username?"@"+modelData.username:"",arrow?"点按重试":""].filter(Boolean).join("  ·  ")
                    onClicked:if(arrow)chat.retryTarget(modelData.id)
                }
            }
        }
    }
    Component {
        id:search
        ColumnLayout {
            id:results
            readonly property bool current:!!chat.keyword && chat.keyword===word.text.trim()
            Field { id:word;Layout.fillWidth:true;placeholderText:"搜索本机聊天记录";maximumLength:256;onAccepted:find.clicked() }
            Hit { id:find;text:"搜索";enabled:!!word.text.trim() && !chat.looking;Layout.fillWidth:true;solid:true;onClicked:{Qt.inputMethod.hide();chat.searchHistory(word.text)} }
            Paragraph {
                visible:results.current
                text:chat.looking?"正在查找…":chat.searchFailed?"查找失败":chat.matches.length ?
                    "本页找到 "+chat.matches.length+" 条" : chat.moreMatches ? "本页没有匹配，还有更早的记录" : "本页没有匹配，已查到最早记录"
            }
            Repeater {
                model:results.current && !chat.looking && !chat.searchFailed ? chat.matches : []
                delegate: MenuRow {
                    required property var modelData
                    required property int index
                    text:modelData.mine?"我":modelData.sender||details.ui.recipient
                    tail:modelData.time||""
                    detail:chat.excerpt(modelData.body||"",chat.keyword).text
                    onClicked:if(chat.openHit(word.text,index))details.ui.navigate("")
                }
            }
            Hit { visible:results.current && chat.moreMatches && !chat.looking;text:"继续查找";Layout.fillWidth:true;onClicked:chat.searchHistory(word.text,true) }
        }
    }
    Component {
        id:groupEdit
        ColumnLayout {
            id:form
            readonly property bool editing:details.page==="edit"
            readonly property bool adding:details.page==="invite"
            Field { id:name;Layout.fillWidth:true;visible:!form.adding;text:form.editing?chat.title:"";placeholderText:"群名称" }
            Field { id:badge;Layout.fillWidth:true;visible:!form.adding;text:form.editing?chat.group.avatar||"":"";placeholderText:"群头像符号（可选）" }
            Hit {
                Layout.fillWidth:true;solid:true;text:form.editing?"保存":form.adding?"邀请":"创建群聊"
                enabled:form.adding ? details.chosen.length===1 : !!name.text.trim()
                onClicked:{
                    const issue=chat.groupIssue(name.text,badge.text)
                    if (issue) return details.ui.hint(issue)
                    if (form.adding) chat.groupAction("invite",details.chosen[0])
                    else if (form.editing) chat.groupAction("edit","",name.text,badge.text)
                    else chat.createGroup(name.text,badge.text,details.chosen)
                    details.ui.navigate("")
                }
            }
            Paragraph { text:"邀请前请先核验好友的设备。";visible:!form.editing }
            Lookup {
                id:contacts
                people:form.editing ? [] : chat.groupFriends.filter(person=>!form.adding ||
                    (!(chat.group.members||[]).some(p=>p.account===person.account) && !(chat.group.offers||[]).includes(person.account)))
                visible:!form.editing && (people.length>=3 || !!text)
                placeholderText:"搜索可邀请的好友"
            }
            Paragraph { visible:!form.editing && !contacts.hits.length;text:contacts.query?"没有找到匹配的好友":"暂无可邀请的好友" }
            Repeater {
                model:contacts.hits
                delegate:MenuRow {
                    required property var modelData
                    readonly property string account:modelData.account
                    readonly property bool trusted:details.available.includes(account)
                    readonly property bool picked:details.chosen.includes(account)
                    text:modelData.name||"";face:"p/"+account;badge:modelData.avatar||""
                    detail:details.ui.handle(modelData)
                    tail:trusted ? picked?"已选择":"选择":"去核验"
                    onClicked:{
                        if (!trusted) { details.ui.talk(account,false); details.ui.navigate("verify");return }
                        if (picked) details.chosen=details.chosen.filter(id=>id!==account)
                        else if (form.adding) details.chosen=[account]
                        else if (details.chosen.length<19) details.chosen=details.chosen.concat([account])
                    }
                }
            }
        }
    }
    Component {
        id:profile
        ColumnLayout {
            spacing:14
            Portrait { key:"p/"+(chat.profile.account||"");name:chat.nick;badge:chat.profile.avatar||"" }
            Paragraph { text:"照片只在本机显示。昵称、头像符号和简介会同步给联系人。" }
            Field { id:nick;Layout.fillWidth:true;placeholderText:"昵称";text:chat.profile.name||"" }
            Field { id:emblem;Layout.fillWidth:true;placeholderText:"头像符号";text:chat.profile.avatar||"" }
            Field { id:bio;Layout.fillWidth:true;placeholderText:"个人简介";text:chat.profile.bio||"" }
            Hit {
                text:"保存资料";solid:true;Layout.fillWidth:true
                onClicked:{
                    const issue=chat.profileIssue(nick.text,emblem.text,bio.text)
                    if (issue) return details.ui.hint(issue)
                    chat.edit(nick.text,emblem.text,bio.text)
                    details.ui.navigate("")
                }
            }
        }
    }
    Component {
        id:security
        ColumnLayout {
            spacing:10
            Rectangle {
                id:connection
                readonly property bool good:!!chat.security.tls && !!chat.security.certificate && details.ui.online
                Layout.fillWidth:true;radius:20;color:details.t.wash
                implicitHeight:summary.implicitHeight+32
                RowLayout {
                    id:summary;anchors.fill:parent;anchors.margins:16;spacing:14
                    Glyph { symbol:connection.good?"shield-check":"sync";tint:details.t.accent;implicitWidth:34;implicitHeight:34 }
                    ColumnLayout {
                        Layout.fillWidth:true;spacing:5
                        Ink { Layout.fillWidth:true;bold:true;size:17;wrapMode:Text.Wrap;text:connection.good?"已验证服务器身份":"正在检查服务器身份" }
                        Ink { Layout.fillWidth:true;wrapMode:Text.Wrap;color:details.t.accent;size:14;text:connection.good?"传输层安全协议（TLS）1.3":"请等待连接恢复" }
                    }
                }
            }
            Title { text:"设备与密钥";Layout.topMargin:8 }
            MenuRow { symbol:"lock-keyhole";text:"本机身份与历史";tail:chat.security.identity && chat.security.archive?"已保护":"请检查";arrow:false }
            MenuRow { symbol:"sync";text:"一次性预密钥";tail:chat.security.stock>=0 ? "剩余 "+chat.security.stock : "检查中";arrow:false
                detail:chat.security.failed?"补充失败，请检查连接":chat.security.pending?"等待服务器确认":"";danger:!!chat.security.failed }
            Paragraph { text:chat.security.signedAt?"签名预密钥更新于 "+Qt.formatDateTime(new Date(Number(chat.security.signedAt)),"yyyy-MM-dd hh:mm"):"签名预密钥状态待同步" }
            RowLayout {
                Layout.fillWidth:true
                Hit { text:"刷新";symbol:"sync";soft:true;onClicked:chat.audit() }
                Item { Layout.fillWidth:true }
                Hit { text:extra.visible?"收起":"连接详情";onClicked:extra.visible=!extra.visible }
            }
            ColumnLayout {
                id:extra;visible:false;Layout.fillWidth:true;spacing:8
                Paragraph { text:"客户端版本 "+(chat.security.client||"—")+" · 服务器自报 "+(chat.security.server||"—") }
                Paragraph { text:"本机签名预密钥第 "+(chat.security.epoch||"—")+" 代" }
                Paragraph { text:details.ui.apple ? "本机密钥由系统钥匙串保护。更换设备或签名身份可能无法读取原有记录。" : "本机密钥由 Android 密钥库保护，换机后需要重新核验联系人。" }
                Hit { text:ids.visible?"隐藏编号":"显示设备与账号编号";onClicked:ids.visible=!ids.visible }
                Paragraph { id:ids;visible:false;text:visible?"设备 "+(chat.security.device||"—")+"\n账号 "+(chat.security.account||"—"):"";wrapMode:Text.WrapAnywhere }
            }
            Rectangle { Layout.fillWidth:true;implicitHeight:1;color:details.t.line;Layout.topMargin:6;Layout.bottomMargin:8 }
            Title { text:"联系人身份" }
            Paragraph { visible:!(chat.security.checks||[]).length;text:"添加好友后，可以在这里核对对方的设备。" }
            Repeater {
                model:chat.security.checks||[]
                delegate:MenuRow {
                    required property var modelData
                    face:"p/"+modelData.account;text:modelData.name;badge:modelData.avatar||""
                    detail:"@"+modelData.username;tail:modelData.changed?"身份变化":modelData.verified?"已核验":"待核验";danger:!!modelData.changed
                    onClicked:{details.ui.talk(modelData.account,false);details.ui.navigate("verify")}
                }
            }
        }
    }
    Component {
        id:lock
        ColumnLayout {
            spacing:14
            Paragraph { text:"锁定后需要本机口令才能继续使用。切到后台会立即锁定，忘记口令无法通过账号密码解锁。" }
            Field { id:old;visible:guard.enabled;Layout.fillWidth:true;secret:true;placeholderText:"当前应用锁口令" }
            Hit {
                Layout.fillWidth:true
                visible:Qt.platform.os==="ios" && guard.enabled && (guard.supported || guard.enrolled)
                text:visible && guard.enrolled ? "关闭生物识别" : "使用面容或触控 ID"
                onClicked:{
                    if (!old.text) return details.ui.hint("请先输入当前应用锁口令")
                    guard.biometrics(old.text,!guard.enrolled)
                    old.clear()
                }
            }
            Field { id:next;Layout.fillWidth:true;secret:true;placeholderText:"新口令，至少 8 个字符" }
            Field { id:repeat;Layout.fillWidth:true;secret:true;placeholderText:"再次输入新口令" }
            MenuRow {
                text:"无操作时锁定";tail:details.minutes?details.minutes+" 分钟":"关闭计时"
                onClicked:details.ui.menu([1,5,15,30,0].map(n=>["clock",n?n+" 分钟":"关闭计时",()=>details.minutes=n]))
            }
            Paragraph { visible:!!text;text:guard.warning;color:details.t.danger }
            Hit { text:guard.enabled?"更新口令":"开启应用锁";Layout.fillWidth:true;solid:true;onClicked:{
                if (next.text!==repeat.text) return details.ui.hint("两次输入的口令不同")
                if (guard.configure(old.text,next.text,details.minutes,false)) details.ui.navigate("")
            }}
            Hit { visible:guard.enabled;text:"关闭应用锁";danger:true;Layout.fillWidth:true;onClicked:if(guard.configure(old.text,"",5,true))details.ui.navigate("") }
        }
    }
    Component {
        id:password
        ColumnLayout {
            spacing:14
            Field { id:old;Layout.fillWidth:true;secret:true;placeholderText:"当前密码" }
            Field { id:next;Layout.fillWidth:true;secret:true;placeholderText:"新密码，建议至少 12 个字符" }
            Field { id:repeat;Layout.fillWidth:true;secret:true;placeholderText:"再次输入新密码" }
            Hit {
                text:"确认修改";Layout.fillWidth:true;solid:true
                onClicked:{
                    if (next.text!==repeat.text || !old.text || chat.passwordIssue(next.text)) return details.ui.hint("请检查当前密码、新密码长度和两次输入")
                    chat.changePassword(old.text,next.text)
                    details.ui.navigate("")
                }
            }
        }
    }
    Component {
        id:notifications
        ColumnLayout {
            spacing:12
            Paragraph { text:"在应用保持连接时提醒。系统冻结或终止应用后，重新登录可以同步离线消息。开启应用锁后，锁定期间不显示提醒。" }
            Paragraph { visible:Qt.platform.os==="ios";text:"免费侧载版没有系统推送。以下选项控制应用内提醒。" }
            MenuRow { visible:Qt.platform.os!=="ios";symbol:"bell";text:"系统通知权限";tail:phone.notifications?"已允许":"未开启";onClicked:phone.request() }
            Repeater {
                model:["显示名字和正文","仅显示名字","仅提示有新消息","关闭提醒"]
                delegate:MenuRow {
                    required property int index
                    required property string modelData
                    text:modelData;symbol:details.level===index?"tick":"stop";arrow:false
                    background:Rectangle { radius:16;color:details.level===index?details.t.wash:"transparent" }
                    onClicked:{phone.level(index);details.level=phone.level()}
                }
            }
        }
    }
    Component {
        id:wallpaper
        ColumnLayout {
            spacing:12
            Repeater {
                model:["纯色","随笔","潮汐","星轨"]
                delegate:Rectangle {
                    required property int index
                    required property string modelData
                    Layout.fillWidth:true;implicitHeight:125;radius:18;color:details.t.paper;clip:true
                    Paper { anchors.fill:parent;style:index }
                    Hit { anchors.centerIn:parent;text:modelData;soft:true;symbol:details.ui.prefs.wallpaper===index?"tick":""
                        onClicked:details.ui.prefs.wallpaper=index }
                    TapHandler { onTapped:details.ui.prefs.wallpaper=index }
                }
            }
        }
    }
}
