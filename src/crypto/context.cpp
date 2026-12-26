#include "device.h"
#include <QJsonArray>

// 服务端只需要群消息上下文，不链接 Windows 私钥存储。
bool Device::Group::valid() const {
    return !room.isNull() && !message.isNull() && epoch > 0 && epoch <= 4096 && head.size() == 32;
}
QJsonArray Device::Group::encode() const {
    return {"cipherchat/group/message/1", room.toString(QUuid::WithoutBraces),
            message.toString(QUuid::WithoutBraces), epoch, QString::fromLatin1(head.toHex())};
}
std::optional<Device::Group> Device::Group::decode(const QJsonArray &row) {
    if (row.size()!=5) return {};
    Group group{QUuid(row.at(1).toString()),QUuid(row.at(2).toString()),row.at(3).toInteger(),
                QByteArray::fromHex(row.at(4).toString().toLatin1())};
    return group.valid() && group.encode()==row ? std::optional{group} : std::nullopt;
}
