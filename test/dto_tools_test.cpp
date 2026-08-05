/**
 * Copyright (c) 2019-2025 Hailo Technologies Ltd. All rights reserved.
 * Distributed under the MIT license (https://opensource.org/licenses/MIT)
 **/
/**
 * @file dto_tools_test.cpp
 * @brief Ollama /api/chat request-body compatibility tests.
 *
 * These tests exercise the same body -> DTO deserialization step that oatpp performs for the
 * `BODY_DTO(Object<ChatParams>, ...)` endpoint parameter of MyController::chat (see
 * src/library/controller/controller.hpp). They intentionally avoid touching HailoRT/generation
 * code so they can run without Hailo hardware or an installed model.
 **/

#include <memory>
#include <stdexcept>
#include <string>

#include <gtest/gtest.h>

#include <oatpp/Types.hpp>
#include <oatpp/data/mapping/ObjectMapper.hpp>
#include <oatpp/json/ObjectMapper.hpp>

#include "dto/DTOs.hpp"

namespace {

std::shared_ptr<oatpp::json::ObjectMapper> make_mapper() {
    return std::make_shared<oatpp::json::ObjectMapper>();
}

}  // namespace

// 1. + non-regression: a classic /api/chat request without a `tools` field at all.
TEST(ChatParamsDeserialization, PlainChatRequestWithoutTools) {
    auto mapper = make_mapper();
    const std::string body = R"({
        "model": "qwen2.5-instruct:1.5b",
        "stream": false,
        "messages": [
            {"role": "user", "content": "Reponds uniquement par OK"}
        ]
    })";

    oatpp::Object<ChatParams> params;
    ASSERT_NO_THROW(params = mapper->readFromString<oatpp::Object<ChatParams>>(body));
    ASSERT_TRUE(params);
    EXPECT_EQ(params->model, "qwen2.5-instruct:1.5b");
    // Note: oatpp::Boolean's operator bool() reflects the *wrapped value*, not presence (unlike
    // Object/Vector wrappers) -- use .get() to check the field was actually set.
    ASSERT_NE(params->stream.get(), nullptr);
    EXPECT_FALSE(*params->stream);
    ASSERT_TRUE(params->messages);
    ASSERT_EQ(params->messages->size(), 1u);
    EXPECT_EQ((*params->messages)[0]->role, "user");
    EXPECT_EQ((*params->messages)[0]->content, "Reponds uniquement par OK");
    EXPECT_FALSE(params->tools);  // absent field -> null, not an error
}

// 2. `tools: []` must be accepted.
TEST(ChatParamsDeserialization, EmptyToolsArrayIsAccepted) {
    auto mapper = make_mapper();
    const std::string body = R"({
        "model": "qwen2.5-instruct:1.5b",
        "stream": false,
        "messages": [{"role": "user", "content": "Bonjour"}],
        "tools": []
    })";

    oatpp::Object<ChatParams> params;
    ASSERT_NO_THROW(params = mapper->readFromString<oatpp::Object<ChatParams>>(body));
    ASSERT_TRUE(params->tools);
    EXPECT_EQ(params->tools->size(), 0u);
}

// 3. A single valid `function` tool definition must be accepted and its fields preserved.
TEST(ChatParamsDeserialization, SingleValidFunctionToolIsAccepted) {
    auto mapper = make_mapper();
    const std::string body = R"({
        "model": "qwen2.5-instruct:1.5b",
        "messages": [{"role": "user", "content": "What's the weather in Paris?"}],
        "tools": [
            {
                "type": "function",
                "function": {
                    "name": "get_weather",
                    "description": "Get the weather for a city",
                    "parameters": {
                        "type": "object",
                        "properties": { "city": { "type": "string" } },
                        "required": ["city"]
                    }
                }
            }
        ]
    })";

    oatpp::Object<ChatParams> params;
    ASSERT_NO_THROW(params = mapper->readFromString<oatpp::Object<ChatParams>>(body));
    ASSERT_TRUE(params->tools);
    ASSERT_EQ(params->tools->size(), 1u);
    const auto& tool = (*params->tools)[0];
    EXPECT_EQ(tool->type, "function");
    ASSERT_TRUE(tool->function);
    EXPECT_EQ(tool->function->name, "get_weather");
    EXPECT_EQ(tool->function->description, "Get the weather for a city");
    EXPECT_TRUE(tool->function->parameters);  // arbitrary JSON schema preserved, not dropped
}

// 4. Multiple tool definitions in the same request must all be accepted.
TEST(ChatParamsDeserialization, MultipleToolsAreAccepted) {
    auto mapper = make_mapper();
    const std::string body = R"({
        "model": "qwen2.5-instruct:1.5b",
        "messages": [{"role": "user", "content": "hi"}],
        "tools": [
            {"type": "function", "function": {"name": "get_weather", "parameters": {"type": "object"}}},
            {"type": "function", "function": {"name": "get_time", "parameters": {"type": "object"}}}
        ]
    })";

    oatpp::Object<ChatParams> params;
    ASSERT_NO_THROW(params = mapper->readFromString<oatpp::Object<ChatParams>>(body));
    ASSERT_TRUE(params->tools);
    ASSERT_EQ(params->tools->size(), 2u);
    EXPECT_EQ((*params->tools)[0]->function->name, "get_weather");
    EXPECT_EQ((*params->tools)[1]->function->name, "get_time");
}

// 5. + 6. An invalid `tools` structure (wrong JSON type) must raise a *controlled* error,
// never crash the process and never silently succeed. Depending on the shape of the mismatch,
// oatpp raises either oatpp::data::mapping::MappingError (see e.g. TreeToObjectMapper::mapString)
// or a plain std::runtime_error carrying the same "[oatpp::...]" internal-error message format
// (see e.g. TreeChildrenOperator, hit when a Vector field receives a non-array/object node) --
// MappingError itself derives from std::runtime_error, so asserting the common base covers both.
// OllamaErrorHandler (see error_handler_test.cpp) turns both into HTTP 400.
TEST(ChatParamsDeserialization, InvalidToolsStructureThrowsControlledError) {
    auto mapper = make_mapper();
    const std::string body = R"({
        "model": "qwen2.5-instruct:1.5b",
        "messages": [{"role": "user", "content": "hi"}],
        "tools": "not-an-array"
    })";

    EXPECT_THROW(mapper->readFromString<oatpp::Object<ChatParams>>(body), std::runtime_error);
}

TEST(ChatParamsDeserialization, ToolsAsObjectInsteadOfArrayThrowsControlledError) {
    auto mapper = make_mapper();
    const std::string body = R"({
        "model": "m",
        "messages": [{"role": "user", "content": "hi"}],
        "tools": {"type": "function"}
    })";

    EXPECT_THROW(mapper->readFromString<oatpp::Object<ChatParams>>(body), std::runtime_error);
}

// 7. + 8. `stream: false` and `stream: true` must both parse correctly.
TEST(ChatParamsDeserialization, StreamTrueAndFalseBothParse) {
    auto mapper = make_mapper();
    for (const bool stream_value : {true, false}) {
        const std::string body = R"({"model": "m", "messages": [{"role":"user","content":"hi"}], "stream": )"
            + std::string(stream_value ? "true" : "false") + "}";
        oatpp::Object<ChatParams> params;
        ASSERT_NO_THROW(params = mapper->readFromString<oatpp::Object<ChatParams>>(body));
        ASSERT_NE(params->stream.get(), nullptr);
        EXPECT_EQ(*params->stream, stream_value);
    }
}

// Messages carrying `tool_calls` (assistant) and role "tool" (tool result) must deserialize
// without error, per the Ollama tool-calling message shapes.
TEST(ChatParamsDeserialization, ToolCallAndToolRoleMessagesAreAccepted) {
    auto mapper = make_mapper();
    const std::string body = R"({
        "model": "m",
        "messages": [
            {"role": "user", "content": "What's the weather in Paris?"},
            {"role": "assistant", "content": "", "tool_calls": [
                {"id": "call_1", "type": "function",
                 "function": {"name": "get_weather", "arguments": {"city": "Paris"}}}
            ]},
            {"role": "tool", "tool_call_id": "call_1", "content": "18C, sunny"}
        ]
    })";

    oatpp::Object<ChatParams> params;
    ASSERT_NO_THROW(params = mapper->readFromString<oatpp::Object<ChatParams>>(body));
    ASSERT_TRUE(params->messages);
    ASSERT_EQ(params->messages->size(), 3u);

    const auto& assistant_msg = (*params->messages)[1];
    ASSERT_TRUE(assistant_msg->tool_calls);
    ASSERT_EQ(assistant_msg->tool_calls->size(), 1u);
    EXPECT_EQ((*assistant_msg->tool_calls)[0]->id, "call_1");
    EXPECT_EQ((*assistant_msg->tool_calls)[0]->function->name, "get_weather");

    const auto& tool_msg = (*params->messages)[2];
    EXPECT_EQ(tool_msg->role, "tool");
    EXPECT_EQ(tool_msg->tool_call_id, "call_1");
    EXPECT_EQ(tool_msg->content, "18C, sunny");
}

// `format` may be either the string "json" (older clients) or a full JSON schema object
// (structured outputs). Both must deserialize without error.
TEST(ChatParamsDeserialization, FormatAsStringAndAsSchemaObjectBothParse) {
    auto mapper = make_mapper();

    const std::string string_format_body = R"({
        "model": "m", "messages": [{"role":"user","content":"hi"}], "format": "json"
    })";
    ASSERT_NO_THROW(mapper->readFromString<oatpp::Object<ChatParams>>(string_format_body));

    const std::string schema_format_body = R"({
        "model": "m", "messages": [{"role":"user","content":"hi"}],
        "format": {"type": "object", "properties": {"answer": {"type": "string"}}}
    })";
    ASSERT_NO_THROW(mapper->readFromString<oatpp::Object<ChatParams>>(schema_format_body));
}

// A well-formed request without `messages` (model load/unload probe) must still parse.
TEST(ChatParamsDeserialization, MissingMessagesIsAcceptedForLoadUnloadProbe) {
    auto mapper = make_mapper();
    const std::string body = R"({"model": "qwen2.5-instruct:1.5b", "keep_alive": 0})";

    oatpp::Object<ChatParams> params;
    ASSERT_NO_THROW(params = mapper->readFromString<oatpp::Object<ChatParams>>(body));
    EXPECT_FALSE(params->messages);
}
