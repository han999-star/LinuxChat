#include <QSet>
#include <QPainter>
#include <QGridLayout>
#include <QRegularExpression>
#include <QTextDocument>
#include <QFileDialog>
#include <QSaveFile>
#include <QStackedWidget>
#include <QTime>
#include <QScrollBar>
#include <QTextTable>
#include <QTimer>
#include <QNetworkProxy>
#include <QApplication>
#include <QWidget>
#include <QTcpSocket>
#include <QTextEdit>
#include <QLineEdit>
#include <QPushButton>
#include <QListWidget>
#include <QLabel>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QAbstractSocket>

class ChatWindow : public QWidget {
    Q_OBJECT
public:
    ~ChatWindow() override {
        socket->disconnect(this);
        socket->abort();
    }
    ChatWindow() {
        setWindowTitle("LinuxChat Qt 客户端"); resize(1060, 720);
        setStyleSheet(R"(
        QWidget {background:#f1f5fa;color:#20344d;font:10pt "Microsoft YaHei UI";}
        QLineEdit,QListWidget,QTextEdit {background:white;border:1px solid #dae3ef;border-radius:10px;padding:10px;}
        QPushButton {background:#2259ce;color:white;border:0;border-radius:8px;padding:10px 16px;}
        QPushButton[tool="true"] {background:white;color:#234170;border:1px solid #d1dfee;padding:9px 8px;}
        QPushButton[tool="true"]:hover {background:#dceaff;}
        QPushButton#exit {background:#feecec;color:#9e3030;}
        QListWidget::item:selected {background:#dbeafe;color:#183762;border-radius:7px;}
        QPushButton:hover {background:#1544aa;}
        QPushButton:disabled {background:#c4d0e1;color:#41546f;}
        QListWidget::item {padding:8px;}
        )");
        host = new QLineEdit("127.0.0.1"); port = new QLineEdit("18888"); name = new QLineEdit;
        connectButton = new QPushButton("连接"); status = new QLabel("未连接");
        messages = new QTextEdit; messages->setReadOnly(true); users = new QListWidget;
        input = new QLineEdit; input->setPlaceholderText("输入消息或命令 /who、/stats、/ping、/help，回车发送"); sendButton = new QPushButton("发送");
        auto *top = new QHBoxLayout; top->addWidget(new QLabel("服务器")); top->addWidget(host); top->addWidget(new QLabel("端口")); top->addWidget(port); top->addWidget(new QLabel("昵称")); top->addWidget(name); top->addWidget(connectButton);
        auto *body = new QHBoxLayout; body->addWidget(messages, 3); auto *side=new QVBoxLayout;
        side->addWidget(roster);
        auto *tools=new QGridLayout;
        int index=0;
        users->setIconSize(QSize(30,30));
        connect(users,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem *item){
            if(!direct || item->text()==name->text().trimmed()) return;
            input->setText("/msg "+item->text()+" "+input->text());
            input->setFocus();
        }); side->addWidget(users);
        side->addWidget(stats); side->addWidget(pulse);
        body->addLayout(side,1);
        for (QString cmd : {"/who","/stats","/ping","/sendfile README.md","/quit"}) {
            auto *b=new QPushButton(cmd=="/who"?"刷新成员":cmd=="/stats"?"运行统计":cmd=="/ping"?"测试心跳":cmd=="/quit"?"退出聊天":"下载 README");
            b->setProperty("tool",true);
            if(cmd=="/quit") b->setObjectName("exit");
            tools->addWidget(b,index/2,index%2,1,index==4?2:1);
            ++index;
            connect(b,&QPushButton::clicked,this,[this,cmd]{dispatch(cmd);});
        }
        side->addLayout(tools);
        stats->setTextFormat(Qt::PlainText);
        stats->setStyleSheet("background:#15345a;color:#f1f6ff;border-radius:10px;padding:14px;");
        pulse->setStyleSheet("color:#04795b;padding:6px;");
        auto *bottom = new QHBoxLayout; bottom->addWidget(input); bottom->addWidget(sendButton);
        auto *layout = new QVBoxLayout(this); layout->setContentsMargins(20,18,20,18); layout->setSpacing(14);
        auto *title=new QLabel("LinuxChat    /    公共聊天室");
        title->setStyleSheet("font-size:20px;font-weight:700;color:#173c85");
        auto *bar=new QHBoxLayout;
        bar->addWidget(title); bar->addStretch(); bar->addWidget(status);
        layout->addLayout(bar);
        layout->addWidget(pages);
        auto *login=new QWidget;
        auto *form=new QVBoxLayout(login);
        form->addStretch();
        auto *heading=new QLabel("加入聊天室");
        heading->setStyleSheet("font-size:26px;font-weight:bold;");
        form->addWidget(heading);
        form->addWidget(new QLabel("请先开启 SSH 转发，再输入昵称。"));
        form->addLayout(top);
        form->addWidget(hint);
        form->addStretch();
        name->setPlaceholderText("昵称");
        auto *chat=new QWidget;
        auto *room=new QVBoxLayout(chat);
        auto *search=new QLineEdit;
        search->setPlaceholderText("搜索本次会话记录，按回车查找下一条");
        connect(search,&QLineEdit::returnPressed,this,[this,search]{
            hintSearch->clear(); if(search->text().isEmpty()) return;
            if(search->text().trimmed().startsWith("/") || search->text().trimmed().startsWith("／")){
                if(!input->text().isEmpty()){hintSearch->setText("请在下方发命令");return;}
                input->setText(search->text()); search->clear(); input->setFocus(); sendMessage(); return;
            }
            if(!messages->find(search->text())){
                messages->moveCursor(QTextCursor::Start);
                if(!messages->find(search->text())) hintSearch->setText("无匹配");
            }
        });
        auto *row=new QHBoxLayout;
        row->addWidget(search);
        auto *save=new QPushButton("导出本次记录");
        save->setProperty("tool",true); row->addWidget(save);
        connect(save,&QPushButton::clicked,this,[this]{
            auto path=QFileDialog::getSaveFileName(this,"导出记录（包含私聊，请妥善保管）","chat.txt","文本 (*.txt)");
            if(path.isEmpty())return;
            QSaveFile file(path);
            auto bytes=messages->toPlainText().toUtf8();
            hintSearch->setText(file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size()&&file.commit()?"已导出":"导出失败");
        });
        row->addWidget(hintSearch); room->addLayout(row);
        room->addLayout(body); room->addLayout(bottom);
        pages->addWidget(login); pages->addWidget(chat);
        connect(name,&QLineEdit::returnPressed,connectButton,&QPushButton::click);
        retry.setSingleShot(true);
        connect(&retry,&QTimer::timeout,this,&ChatWindow::connectServer);
        transfer.setSingleShot(true);
        connect(&transfer,&QTimer::timeout,this,[this]{
            messages->append("下载超时，文件未保存"); socket->abort();
        });
        socket = new QTcpSocket(this);
        socket->setProxy(QNetworkProxy::NoProxy);
        sendButton->setEnabled(false);
        deadline.setSingleShot(true);
        connect(&deadline, &QTimer::timeout, this, [this]{
            messages->append("[错误] 未收到 LinuxChat 欢迎消息，请检查 SSH 转发和服务端");
            socket->abort();
        });
        connect(&statsTimer, &QTimer::timeout, this, [this]{
            if (ready && destination.isEmpty() && socket->bytesToWrite()==0
                && socket->state()==QAbstractSocket::ConnectedState)
                socket->write("/stats\n");
        });
        connect(&heartbeat, &QTimer::timeout, this, [this]{
            if (ready) socket->write("/ping\n");
        });
        connect(socket, &QTcpSocket::stateChanged, this, [this](QAbstractSocket::SocketState state){
            bool idle = state == QAbstractSocket::UnconnectedState;
            connectButton->setEnabled(idle);
            if (idle) {
                deadline.stop(); heartbeat.stop(); statsTimer.stop(); pending.clear(); ready=false;
                transfer.stop(); destination.clear(); payload.clear(); remaining=-1;
                if (resume && attempts<3) {
                    retry.start(1000 << attempts++);
                    messages->append(QString("连接中断，正在重试 %1/3").arg(attempts));
                } else {
                    resume=false; pages->setCurrentIndex(0);
                    hint->setText("连接已结束，请检查服务端与 SSH 转发后重新加入。");
                }
                sendButton->setEnabled(false); users->clear(); stats->clear(); pulse->clear();
                status->setText("未连接");
            }
        });
        connect(connectButton, &QPushButton::clicked, this, &ChatWindow::connectServer);
        connect(sendButton, &QPushButton::clicked, this, &ChatWindow::sendMessage);
        connect(input, &QLineEdit::returnPressed, this, &ChatWindow::sendMessage);
        connect(socket, &QTcpSocket::readyRead, this, &ChatWindow::readMessages);
        connect(socket, &QTcpSocket::connected, this, &ChatWindow::onConnected);
        connect(socket, &QTcpSocket::disconnected, this, &ChatWindow::onDisconnected);
        connect(socket, &QAbstractSocket::errorOccurred, this, &ChatWindow::onError);
    }
private slots:
    void connectServer() {
        if (socket->state() == QAbstractSocket::ConnectedState || socket->state() == QAbstractSocket::ConnectingState) {
            messages->append("[提示] 已经连接或正在连接，请勿重复点击"); return;
        }
        auto nick=name->text().trimmed();
        if(nick.isEmpty() || nick.toUtf8().size()>30 || nick.contains(' ') || !port->text().toUShort() || host->text().trimmed().isEmpty()){
            hint->setText("请检查地址、端口和昵称（不含空格，最多 30 字节）"); return;
        }
        if(!resume){attempts=0; messages->clear(); input->clear();}
        hint->clear();
        messages->append("[系统] 正在连接..."); status->setText("连接中");
        deadline.start(10000); socket->connectToHost(host->text().trimmed(), port->text().toUShort());
    }
    void onConnected() {
        status->setText("等待确认"); messages->append("[系统] TCP 已接通，等待 LinuxChat 确认");
        QByteArray nick = name->text().trimmed().toUtf8(); nick.append('\n');
        if (socket->write(nick) == -1) messages->append("[错误] 昵称发送失败：" + socket->errorString());
        socket->flush();
    }
    void onDisconnected() { status->setText("已断开"); messages->append("[系统] 连接断开"); }
    void onError(QAbstractSocket::SocketError) { hint->setText(socket->errorString()); status->setText("连接错误"); messages->append("[错误] " + socket->errorString()); }
    void sendMessage() {
        if (!ready || socket->state() != QAbstractSocket::ConnectedState) { messages->append("[错误] 当前未连接服务器"); return; }
        const QString text = input->text(); if (text.isEmpty()) return;
        if(dispatch(text.trimmed())) input->clear();
    }
    bool dispatch(QString text) {
        if(text.startsWith("／")) text[0]='/';
        if(text.startsWith("/")){
            // Only normalize the command verb. Filenames, nicknames and messages are case-sensitive.
            auto cmd=text.section(' ',0,0);
            text.replace(0,cmd.size(),cmd.toLower());
        }
        if(text=="/help"){
            bubble("/who 在线成员   /stats 运行统计   /ping 心跳\n/msg 昵称 内容   /sendfile README.md   /quit 退出",false);
            return true;
        }
        if(text=="/quit"){
            retry.stop(); resume=false;
            if(ready) socket->write("/quit\n");
            socket->disconnectFromHost(); pages->setCurrentIndex(0);
            return true;
        }
        if(!ready || text.isEmpty()) return false;
        if(!destination.isEmpty()){messages->append("文件下载中，请稍后重试");return false;}
        if(text.startsWith("/msg",Qt::CaseInsensitive)){
            if(!direct || !text.startsWith("/msg ") || text.section(' ',2).trimmed().isEmpty()){
                messages->append("未发送。需要新版服务端和格式 /msg 昵称 内容"); return false;
            }
        } else if(text.startsWith("/") && !QStringList{"/ping","/stats","/who","/sendfile README.md"}.contains(text)){
            messages->append("未知命令，未发送"); return false;
        }
        if(text.toUtf8().size()>1000){messages->append("消息超过 1000 字节"); return false;}
        if(text.startsWith("/sendfile")){
            if(text!="/sendfile README.md"){messages->append("仅支持 README.md"); return false;}
            auto path=QFileDialog::getSaveFileName(this,"保存项目说明","README.md","Markdown (*.md)");
            if(path.isEmpty() || !ready) return false;
            destination=path; transfer.start(15000);
        }
        QByteArray data=text.toUtf8()+"\n";
        if(socket->write(data)!=data.size()){socket->abort();return false;}
        if(text=="/who" || text=="/stats" || text=="/ping"){
            pending.insert(text);
            messages->append("已发送 "+text);
        }
        if(!text.startsWith("/")) bubble(text,true);
        input->setFocus();
        return true;
    }
    void bubble(QString text,bool mine) {
        auto c=messages->textCursor(); c.movePosition(QTextCursor::End);
        c.insertBlock();
        bool dm=text.startsWith("私聊 ");
        QString sender=mine?"我":"聊天室";
        if(!mine && text.startsWith("[") && text.contains("] ")){
            int n=text.indexOf("] "); sender=text.mid(1,n-1);text=text.mid(n+2);
        }
        auto block=c.blockFormat();
        block.setAlignment(mine?Qt::AlignRight:Qt::AlignLeft);
        block.setTopMargin(10); block.setBottomMargin(2);
        c.setBlockFormat(block);
        QTextCharFormat label; label.setForeground(QColor("#516987"));
        c.insertText(sender+"   "+QTime::currentTime().toString("HH:mm:ss"),label);
        QTextTableFormat fmt;
        fmt.setBorder(0); fmt.setCellPadding(10); fmt.setCellSpacing(0);
        fmt.setAlignment(mine?Qt::AlignRight:Qt::AlignLeft);
        auto *table=c.insertTable(1,1,fmt);
        auto item=table->cellAt(0,0);
        auto style=item.format();
        style.setBackground(QColor(dm?"#ede4ff":mine?"#2359cb":"#e8eff8"));
        item.setFormat(style);
        QTextCharFormat ink; ink.setForeground(QColor(dm?"#5c2c94":mine?"white":"#162e4e"));
        item.firstCursorPosition().insertText(text,ink);
        c.movePosition(QTextCursor::End);
        c.setBlockFormat(QTextBlockFormat()); c.setCharFormat(QTextCharFormat());
        messages->moveCursor(QTextCursor::End);
        messages->ensureCursorVisible();
    }
    void refresh() {
        if(ready) socket->write("/who\n");
    }
    void readMessages() {
        while (socket->bytesAvailable() || remaining==0) {
            if(remaining>=0){
                auto bytes=socket->read(remaining);
                if(bytes.isEmpty() && remaining) return;
                payload+=bytes; remaining-=bytes.size();
                if(remaining) return;
                QSaveFile file(destination);
                bool ok=file.open(QIODevice::WriteOnly) && file.write(payload)==payload.size() && file.commit();
                messages->append(ok?QString("已保存 README.md（%1 字节）").arg(payload.size()):"保存失败");
                transfer.stop(); destination.clear(); remaining=-1; payload.clear();
                continue;
            }
            if(!socket->canReadLine()) {
                if(socket->bytesAvailable()>65536) socket->abort();
                return;
            }
            QString line = QString::fromUtf8(socket->readLine()).trimmed();
            if (!ready && line.startsWith("commands:") && line.contains("/who")) {
                direct=line.contains(" /msg ");
                messages->append(direct?"双击成员可发送私聊，仅本次有效":"旧版服务端，私聊已禁用");
                ready=true; resume=true; attempts=0; pages->setCurrentIndex(1); deadline.stop(); heartbeat.start(30000);
                status->setText("已连接"); sendButton->setEnabled(true);
                input->setFocus(); refresh();
                statsTimer.start(1000);
                continue;
            }
            if(line.startsWith("FILE ")){
                bool ok=false;
                auto size=line.section(' ',2).toLongLong(&ok);
                if(destination.isEmpty() || !line.startsWith("FILE README.md ") || !ok || size<0 || size>1048576){
                    socket->abort(); return;
                }
                remaining=size; continue;
            }
            if(line=="file open failed"){transfer.stop(); destination.clear();}
            QString key;
            if(line=="/pong") key="/ping";
            else if(line.startsWith("online:")) key="/who";
            else if(line.startsWith("stats:")) key="/stats";
            if(!key.isEmpty() && pending.remove(key)) bubble(line,false);
            if (line=="/pong") {pulse->setText("● 心跳正常  "+QTime::currentTime().toString("HH:mm:ss")); continue;}
            if (line.startsWith("stats:")) {auto match=QRegularExpression(R"(online=(\d+) messages=(\d+) uptime=(\d+)s)").match(line);
                if(match.hasMatch()){
                    int t=match.captured(3).toInt();
                    stats->setText(QString("当前在线    %1 人\n公共消息    %2 条\n运行时间    %3 分 %4 秒").arg(match.captured(1),match.captured(2)).arg(t/60).arg(t%60));
                } continue;}
            if (line.startsWith("[server] ")) {messages->append(line.toHtmlEscaped()); QTimer::singleShot(300,this,&ChatWindow::refresh); continue;}
            if(line.startsWith("DM-OK ")) {bubble("私聊 → "+line.mid(6),true); continue;}
            if(line.startsWith("DM-FROM ")) {bubble("私聊 ← "+line.mid(8),false); continue;}
            if(line.startsWith("DM-ERROR")) {messages->append("私聊失败，请确认对方在线且昵称正确"); continue;}
            if (!line.startsWith("online:")) bubble(line,false);
            if (line.startsWith("online:")) { users->clear(); for (const QString &u : line.mid(7).split(' ', Qt::SkipEmptyParts)) {
                QPixmap pic(60,60); pic.fill(Qt::transparent);
                QPainter paint(&pic); paint.setRenderHint(QPainter::Antialiasing);
                paint.setPen(Qt::NoPen);paint.setBrush(QColor::fromHsv(qHash(u)%360,145,160));
                paint.drawEllipse(1,1,58,58);paint.setPen(Qt::white);
                QFont f=font();f.setPixelSize(28);f.setBold(true);paint.setFont(f);
                paint.drawText(pic.rect(),Qt::AlignCenter,u.left(1).toUpper());paint.end();
                users->addItem(new QListWidgetItem(QIcon(pic),u));
            }
            roster->setText(QString("在线成员  %1   ·   双击私聊").arg(users->count())); }
        }
    }
private:
    QLabel *roster=new QLabel("在线成员"), *hintSearch=new QLabel;
    QLabel *pulse=new QLabel("等待心跳"), *stats=new QLabel("点击运行统计查看");
    QStackedWidget *pages=new QStackedWidget;
    QLabel *hint=new QLabel;
    QTimer retry,transfer;
    bool resume=false, direct=false;
    int attempts=0;
    QSet<QString> pending;
    QString destination;
    QByteArray payload;
    qint64 remaining=-1;
    QTimer deadline, heartbeat, statsTimer; bool ready=false;
    QTcpSocket *socket; QLineEdit *host,*port,*name,*input; QPushButton *connectButton,*sendButton; QLabel *status; QTextEdit *messages; QListWidget *users;
};
#include "qt_client.moc"
int main(int argc, char *argv[]) { QApplication app(argc, argv); ChatWindow w; w.show(); return app.exec(); }
