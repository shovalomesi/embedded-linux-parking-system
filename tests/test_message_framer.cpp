
/**
 * @file test_message_framer.cpp
 * @brief Automated tests for bounded TCP message framing.
 */

#include "message_framer.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {

using parking::FrameStatus;
using parking::MessageFramer;

int passed = 0;
int failed = 0;

/**
 * @brief Records and displays a test result.
 */
void check(const std::string& name, bool condition)
{
    if (condition) {
        ++passed;
        std::cout << "[PASS] " << name << '\n';
    }
    else {
        ++failed;
        std::cerr << "[FAIL] " << name << '\n';
    }
}

/**
 * @brief Stores completed messages and framing errors.
 */
struct FeedResult {
    std::vector<std::string> messages;
    std::size_t oversized_count = 0;
};

/**
 * @brief Feeds a chunk of bytes into a message framer.
 *
 * @param framer Framer instance to process the bytes.
 * @param data Incoming byte sequence.
 * @return Completed messages and oversized-message count.
 */
FeedResult feed(
    MessageFramer& framer,
    std::string_view data)
{
    FeedResult result;

    for (const char byte : data) {
        const auto status = framer.push_byte(byte);

        if (status == FrameStatus::MessageReady) {
            result.messages.emplace_back(framer.message());
        }
        else if (status == FrameStatus::MessageTooLong) {
            ++result.oversized_count;
        }
    }

    return result;
}

} // anonymous namespace

int main()
{
    const std::string start =
        "START,1001,31.2520,34.7915\n";

    const std::string end =
        "END,1001,31.2520,34.7915\n";

    constexpr std::size_t max_length =
        PARKING_MAX_MESSAGE_LENGTH;

    // 1. Initial state: 3 tests.

    {
        MessageFramer framer;

        check("Initial buffer is empty",
              framer.buffered_size() == 0);

        check("No initial completed message",
              framer.message().empty());

        check("Initial state is not discarding",
              !framer.is_discarding());
    }

    // 2. Complete message: 4 tests.

    {
        MessageFramer framer;

        const auto result = feed(framer, start);

        check("Complete message produces one frame",
              result.messages.size() == 1);

        check("Complete message content matches",
              result.messages ==
                  std::vector<std::string>{start});

        check("Completed message view is available",
              framer.message() == start);

        check("Completed message length matches",
              framer.buffered_size() == start.size());
    }

    // 3. Fragmented message: 4 tests.

    {
        MessageFramer framer;

        const auto first = feed(framer, "START,1001,");

        check("First fragment produces no message",
              first.messages.empty() &&
              first.oversized_count == 0);

        check("First fragment remains buffered",
              framer.buffered_size() == 11);

        const auto second =
            feed(framer, "31.2520,34.7915");

        check("Second fragment remains incomplete",
              second.messages.empty() &&
              framer.message().empty());

        const auto third = feed(framer, "\n");

        check("Final fragment completes message",
              third.messages ==
                  std::vector<std::string>{start});
    }

    // 4. Consecutive messages: 3 tests.

    {
        MessageFramer framer;

        const auto result =
            feed(framer, start + end + start);

        check("Three consecutive messages extracted",
              result.messages.size() == 3);

        check("Consecutive messages preserve order",
              result.messages ==
                  std::vector<std::string>{
                      start, end, start});

        check("Consecutive messages produce no errors",
              result.oversized_count == 0);
    }

    // 5. Empty messages: 2 tests.

    {
        MessageFramer framer;

        const auto result = feed(framer, "\n");

        check("Newline alone produces an empty frame",
              result.messages ==
                  std::vector<std::string>{"\n"});

        const auto repeated = feed(framer, "\n\n");

        check("Consecutive empty frames are preserved",
              repeated.messages ==
                  std::vector<std::string>{"\n", "\n"});
    }

    // 6. Message length boundaries: 6 tests.

    {
        MessageFramer framer;

        const std::string below_limit =
            std::string(max_length - 2, 'A') + "\n";

        const auto below = feed(framer, below_limit);

        check("Accept message of 127 bytes",
              below.messages ==
                  std::vector<std::string>{below_limit});

        check("127-byte message produces no error",
              below.oversized_count == 0);

        const std::string exact_limit =
            std::string(max_length - 1, 'B') + "\n";

        const auto exact = feed(framer, exact_limit);

        check("Accept message of exactly 128 bytes",
              exact.messages ==
                  std::vector<std::string>{exact_limit});

        check("Maximum-length frame size is correct",
              framer.buffered_size() == max_length);

        const std::string above_limit =
            std::string(max_length, 'C') + "\n";

        const auto above = feed(framer, above_limit);

        check("Reject message of 129 bytes",
              above.messages.empty() &&
              above.oversized_count == 1);

        check("Buffer cleared after oversized frame",
              framer.buffered_size() == 0 &&
              framer.message().empty() &&
              !framer.is_discarding());
    }

    // 7. Oversized messages and recovery: 6 tests.

    {
        MessageFramer framer;

        const auto prefix = feed(
            framer,
            std::string(max_length - 1, 'X'));

        check("127 payload bytes remain incomplete",
              prefix.messages.empty() &&
              prefix.oversized_count == 0 &&
              framer.buffered_size() == max_length - 1);

        check("128th non-newline byte detects overflow",
              framer.push_byte('X') ==
                  FrameStatus::MessageTooLong);

        check("Framer enters discard mode",
              framer.is_discarding() &&
              framer.buffered_size() == 0);

        const auto extra =
            feed(framer, "IGNORED DATA");

        check("Discard mode produces no repeated error",
              extra.messages.empty() &&
              extra.oversized_count == 0 &&
              framer.is_discarding());

        check("Newline exits discard mode",
              framer.push_byte('\n') ==
                  FrameStatus::Incomplete &&
              !framer.is_discarding());

        const auto recovered = feed(framer, start);

        check("Valid message accepted after recovery",
              recovered.messages ==
                  std::vector<std::string>{start} &&
              recovered.oversized_count == 0);
    }

    // 8. Large incoming stream: 3 tests.

    {
        MessageFramer framer;

        const std::string large_data(
            1024 * 1024, 'Z');

        const auto large = feed(framer, large_data);

        check("One megabyte produces one overflow error",
              large.oversized_count == 1 &&
              large.messages.empty());

        check("Large stream does not grow internal buffer",
              framer.buffered_size() == 0 &&
              framer.is_discarding());

        const auto recovered =
            feed(framer, "\n" + start + end);

        check("Recover after large oversized stream",
              recovered.messages ==
                  std::vector<std::string>{start, end} &&
              recovered.oversized_count == 0);
    }

    // 9. Reset behavior: 4 tests.

    {
        MessageFramer framer;

        (void)feed(framer, "START,1001,");

        framer.reset();

        check("Reset clears incomplete message",
              framer.buffered_size() == 0 &&
              framer.message().empty());

        (void)feed(framer, start);

        framer.reset();

        check("Reset clears completed message",
              framer.buffered_size() == 0 &&
              framer.message().empty());

        (void)feed(
            framer,
            std::string(max_length, 'X'));

        framer.reset();

        check("Reset clears discard mode",
              !framer.is_discarding() &&
              framer.buffered_size() == 0);

        const auto result = feed(framer, end);

        check("Framer accepts new message after reset",
              result.messages ==
                  std::vector<std::string>{end});
    }

    // 10. Independent client state: 3 tests.

    {
        MessageFramer first_client;
        MessageFramer second_client;

        (void)feed(first_client, "START,1001,");

        const auto second_result =
            feed(second_client, end);

        check("Second client has independent message",
              second_result.messages ==
                  std::vector<std::string>{end});

        check("First client retains its own fragment",
              first_client.buffered_size() == 11 &&
              first_client.message().empty());

        const auto first_result =
            feed(first_client, "31.2520,34.7915\n");

        check("First client completes independent message",
              first_result.messages ==
                  std::vector<std::string>{start});
    }

    // 11. Binary data preservation: 2 tests.

    {
        MessageFramer framer;

        const std::string binary("A\0B\n", 4);

        const auto result = feed(framer, binary);

        check("Embedded null byte is preserved",
              result.messages ==
                  std::vector<std::string>{binary});

        check("Binary frame length is preserved",
              framer.message().size() == binary.size());
    }

    std::cout << "\n==============================\n";
    std::cout << "Message Framer Tests\n";
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';
    std::cout << "Total:  " << passed + failed << '\n';
    std::cout << "==============================\n";

    return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
