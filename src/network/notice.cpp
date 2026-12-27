#include "notice.h"
#include <QHash>

namespace {
const QHash<QString,QString> risks={
    {"certificate_rejected","服务器证书验证失败，已停止连接。\n请向管理员核对地址和证书。"},
    {"secure_connection_failed","无法建立安全连接，已停止登录。请联系管理员。"},
    {"invalid_ca","无法读取信任证书，请在连接设置中重新选择。"},
    {"device_storage_unavailable","无法读取本机身份，已停止登录。请检查本机资料。"},
    {"identity_unavailable","本机身份无法验证，已停止登录。"},
    {"identity_version_mismatch","设备身份不一致，已停止连接。请先核对设备。"},
    {"account_device_conflict","账号已绑定其他设备。请使用原设备登录，或在原设备丢失后申请恢复。"},
    {"identity_conflict","设备身份有冲突。请与对方核对设备，不要继续发送。"},
    {"identity_rejected","无法信任这台设备。请再次与对方确认。"},
    {"number_mismatch","安全号码不一致。请先与对方核对身份。"},
    {"prekey_epoch_conflict","设备安全记录不一致，已停止连接。请联系管理员。"},
    {"prekey_storage","无法保存设备安全信息。请检查本机存储空间。"},
    {"prekey_invalid_material","无法验证对方的安全信息，请先核对身份。"},
    {"prekey_device_replaced","对方的设备已变化，请重新核对身份。"},
    {"unexpected_bundle","收到意外的设备安全信息，已停止连接。"},
    {"decrypt_failed","有一条消息未通过验证，无法显示。请核对联系人身份。"},
    {"group_decrypt_failed","有一条群消息未通过验证，无法显示。请核对群成员身份。"},
    {"group_identity_or_history_conflict","无法验证群成员或群记录。请与群主核对成员身份。"},
    {"invalid_group_response","收到异常的群信息，已停止此次更新。"},
    {"group_encrypt_failed","无法安全发送群消息，请稍后重试。"},
    {"history_storage_unavailable","无法保存或读取本机聊天记录。请检查存储空间和访问权限。"},
    {"group_history_unavailable","无法保存或读取群聊记录。请检查本机存储。"},
    {"group_storage_unavailable","无法保存或读取群资料，请检查本机存储。"},
    {"recovery_failed","设备恢复未完成，请重新确认当前设备。"},
    {"logout_unconfirmed","尚未确认退出登录，请检查网络和账号安全。"},
    {"blob_authentication","文件验证失败，无法打开。请向发送者核实文件。"},
    {"blob_invalid","文件信息异常，无法打开。请让对方重新发送。"},
    {"blob_identity_changed","设备或群成员已变化，已停止传输。请重新核验。"}
};

const QHash<QString,QString> messages={
    {"connection_timeout","连接超时，请检查网络和连接设置。"},
    {"network_offline","无法连接，请检查网络和连接设置。"},
    {"disconnected","连接已断开，请重新登录。"},
    {"duplicate_name","这个昵称已被使用，请换一个。"},
    {"invalid_credentials","用户名或密码错误。"},
    {"invalid_registration","请检查昵称、用户名和密码是否符合要求。"},
    {"invalid_login","请填写用户名和密码。"},
    {"empty_name","请输入显示昵称。"},
    {"invalid_nickname","昵称可用中英文、数字、下划线或短横线，最多 24 个字符。"},
    {"invalid_username","用户名请使用 3 至 24 个英文字母、数字或下划线。"},
    {"invalid_password","密码长度不合要求，建议使用 12 至 64 个字符。"},
    {"short_password","密码太短，建议至少使用 12 个字符。"},
    {"long_password","密码太长，请缩短后重试。"},
    {"registration_unavailable","暂时无法注册。用户名或这台设备可能已被使用，也可能已达人数上限。"},
    {"login_rate_limited","尝试次数太多，请稍后再试。"},
    {"missing_connection","请先完成连接设置。"},
    {"missing_login","请填写连接设置和昵称。"},
    {"missing_recovery","请填写用户名、密码和 32 位恢复码。"},
    {"invalid_recovery","密码或恢复码错误，或恢复码已过期。"},
    {"recovery_storage","未能更换设备，原设备仍然有效。"},
    {"recovery_requires_fresh_profile","这台设备已有登录资料。请使用未登录过的新设备资料。"},
    {"password_changed","密码已修改"},
    {"account_unavailable","暂时无法完成账号操作，请稍后重试。"},
    {"account_storage","账号服务暂时不可用，请稍后再试。"},
    {"invalid_profile","昵称、头像符号或简介不符合要求，请检查长度和特殊字符。"},
    {"invalid_contact","未能找到这位好友，请核对账号。"},
    {"contact_unavailable","暂时无法完成操作，请检查好友关系或黑名单。"},
    {"group_identity_unverified","请先与好友核对安全号码。"},
    {"group_epoch_mismatch","群成员已变化，已停止向原成员发送。"},
    {"group_rate_limited","群成员变化较快，请稍后再试。"},
    {"group_request_timeout","群聊暂时没有响应，请稍后再试。"},
    {"group_unavailable","群聊暂时不可用，请稍后再试。"},
    {"group_forbidden","你没有权限执行这项操作。"},
    {"group_unknown","未找到这个群聊，请刷新群资料。"},
    {"invalid_group_request","请检查群名称和所选成员。"},
    {"group_session_failed","暂时无法向部分群成员发送，请稍后重试。"},
    {"group_queue_full","待发送的群消息过多，内容已保留，请稍后重试。"},
    {"queue_full","待送达的消息过多，请稍后重试。"},
    {"retry_unavailable","现在无法重试。请查看消息详情。"},
    {"spool_storage","暂时无法接收这条消息，请稍后重试。"},
    {"no_prekey","对方设备暂时无法接收新消息，请稍后重试。"},
    {"prekey_not_ready","设备还未准备好，请稍后再试。"},
    {"unaccepted_message_limit","待确认的消息太多。登录后请先确认新联系人。"},
    {"blob_cancelled","已取消传输"},
    {"blob_disconnected","网络中断，文件未传完。"},
    {"blob_timeout","文件传输超时，请稍后重试。"},
    {"blob_quota","文件存储空间不足，请稍后重试。"},
    {"blob_storage","暂时无法保存文件，请稍后重试。"},
    {"blob_conflict","文件信息不一致，传输已停止。"},
    {"blob_incomplete","文件未传完，请重试。"},
    {"blob_size","文件大小不符合要求。"},
    {"blob_read","无法读取文件，请检查文件和访问权限。"},
    {"blob_encrypt","无法安全发送文件，请检查文件后重试。"},
    {"blob_unavailable","文件暂时不可用，可能已过期或访问权限已变化。"},
    {"blob_export","无法保存，请选择一个可写位置和未使用的文件名。"}
};
}

QString Notice::text(const QString &code) {
    if (code.isEmpty()) return {};
    if (risks.contains(code)) return risks.value(code);
    return messages.value(code);
}

bool Notice::urgent(const QString &code) {
    return risks.contains(code);
}
