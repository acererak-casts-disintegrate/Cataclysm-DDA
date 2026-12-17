#pragma once
#ifndef CATA_SRC_MESSAGE_LOGFMT_H
#define CATA_SRC_MESSAGE_LOGFMT_H

#include <string>

/**
 * One message-log line in logfmt, as the message log's copy key writes it:
 * `turn=<turn> ago="<ago>" type=<type> message="<message>"` and a newline.
 * Colour tags are removed from the message; backslashes, double quotes and newlines in
 * `ago` and the message are escaped.
 */
std::string message_logfmt_line( int turn, const std::string &ago, const std::string &type,
                                 const std::string &message );

#endif // CATA_SRC_MESSAGE_LOGFMT_H
