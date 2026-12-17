#include "message_logfmt.h"

#include "output.h"
#include "string_formatter.h"

static std::string logfmt_quoted( std::string value )
{
    replace_substring( value, "\\", "\\\\", true );
    replace_substring( value, "\"", "\\\"", true );
    replace_substring( value, "\n", "\\n", true );
    return "\"" + value + "\"";
}

std::string message_logfmt_line( int turn, const std::string &ago, const std::string &type,
                                 const std::string &message )
{
    return string_format( "turn=%d ago=%s type=%s message=%s\n", turn, logfmt_quoted( ago ), type,
                          logfmt_quoted( remove_color_tags( message ) ) );
}
