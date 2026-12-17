#include <string>

#include "cata_catch.h"
#include "message_logfmt.h"

TEST_CASE( "message_logfmt_line_quotes_and_escapes", "[messages]" )
{
    CHECK( message_logfmt_line( 12345, "1 minute", "good", "You reload your rifle." ) ==
           "turn=12345 ago=\"1 minute\" type=good message=\"You reload your rifle.\"\n" );
    CHECK( message_logfmt_line( 7, "0 seconds", "bad", "You lost the conduct \"Nudist\"." ) ==
           "turn=7 ago=\"0 seconds\" type=bad message=\"You lost the conduct \\\"Nudist\\\".\"\n" );
    CHECK( message_logfmt_line( 7, "0 seconds", "info", "C:\\temp\nnext line" ) ==
           "turn=7 ago=\"0 seconds\" type=info message=\"C:\\\\temp\\nnext line\"\n" );
}

TEST_CASE( "message_logfmt_line_drops_colour_tags", "[messages]" )
{
    CHECK( message_logfmt_line( 1, "1 second", "warning",
                                "<color_red>Danger</color> close by" ) ==
           "turn=1 ago=\"1 second\" type=warning message=\"Danger close by\"\n" );
}
