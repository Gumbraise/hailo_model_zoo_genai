/**
 * Copyright (c) 2019-2025 Hailo Technologies Ltd. All rights reserved.
 * Distributed under the MIT license (https://opensource.org/licenses/MIT)
 **/
/**
 * @file error_handler_integration_test.cpp
 * @brief End-to-end reproduction of the "tools" bug: a real HTTP request goes through
 * HttpRouter + HttpProcessor + BODY_DTO deserialization + the OllamaErrorHandler installed on
 * the connection handler, exactly like a real `curl .../api/chat` request does. Uses oatpp's
 * in-process virtual network interface (no real socket/port), so this needs no free port and
 * cannot collide with a hailo-ollama server already running on the machine.
 *
 * A plain unit test that constructs the exception directly (see error_handler_test.cpp) does
 * not by itself prove the *real* server behaves the same way -- this test is the closest
 * in-process equivalent to the manual curl repro used to find this bug.
 **/

#include <chrono>
#include <future>
#include <memory>
#include <string>
#include <thread>

#include <gtest/gtest.h>

#include <oatpp/data/buffer/IOBuffer.hpp>
#include <oatpp/data/stream/BufferStream.hpp>
#include <oatpp/json/ObjectMapper.hpp>
#include <oatpp/macro/codegen.hpp>
#include <oatpp/network/Server.hpp>
#include <oatpp/network/virtual_/Interface.hpp>
#include <oatpp/network/virtual_/client/ConnectionProvider.hpp>
#include <oatpp/network/virtual_/server/ConnectionProvider.hpp>
#include <oatpp/web/server/HttpConnectionHandler.hpp>
#include <oatpp/web/server/HttpRouter.hpp>
#include <oatpp/web/server/api/ApiController.hpp>

#include "controller/error_handler.hpp"
#include "dto/DTOs.hpp"

namespace {

#include OATPP_CODEGEN_BEGIN(ApiController)

// Minimal stand-in for MyController: only enough to exercise BODY_DTO(Object<ChatParams>, ...)
// deserialization through the real oatpp request pipeline, without any HailoRT dependency.
class TestChatController : public oatpp::web::server::api::ApiController {
public:
    explicit TestChatController(const std::shared_ptr<ObjectMapper>& objectMapper)
        : oatpp::web::server::api::ApiController(objectMapper) {}

    static std::shared_ptr<TestChatController> createShared(const std::shared_ptr<ObjectMapper>& objectMapper) {
        return std::make_shared<TestChatController>(objectMapper);
    }

    ENDPOINT("POST", "/api/chat", chat, BODY_DTO(Object<ChatParams>, params)) {
        (void) params;
        return createResponse(Status::CODE_200, "ok");
    }
};

#include OATPP_CODEGEN_END(ApiController)

// Sends `request` over a fresh virtual connection to the given server and returns everything
// read back before the connection closes (the request always sets `Connection: close`, and
// oatpp's HttpProcessor additionally always closes the connection itself whenever the error
// handler was invoked -- see HttpProcessor::processNextRequest -- so this reliably terminates).
std::string send_and_receive(
    const std::shared_ptr<oatpp::network::ClientConnectionProvider>& clientConnectionProvider,
    const std::string& request) {
    auto connection = clientConnectionProvider->get();
    connection.object->setInputStreamIOMode(oatpp::data::stream::IOMode::BLOCKING);

    oatpp::data::stream::BufferInputStream input_stream(request);
    oatpp::data::buffer::IOBuffer send_buffer;
    oatpp::data::stream::transfer(
        &input_stream, connection.object.get(), 0, send_buffer.getData(), send_buffer.getSize());

    oatpp::data::stream::BufferOutputStream receive_stream;
    oatpp::data::buffer::IOBuffer receive_buffer;
    oatpp::data::stream::transfer(
        connection.object.get(), &receive_stream, 0, receive_buffer.getData(), receive_buffer.getSize());

    return receive_stream.toString();
}

}  // namespace

// Sends a real HTTP POST to /api/chat with a malformed `tools` field ("tools": "oops", the
// exact real-world request that triggered this whole investigation) through the actual
// router -> HttpProcessor -> BODY_DTO deserialization -> OllamaErrorHandler pipeline.
TEST(OllamaErrorHandlerIntegrationTest, MalformedToolsFieldReturnsHttp400OverRealPipeline) {
    // Runs on its own thread with a hard timeout: if anything about the in-process server/client
    // setup misbehaves (rather than the assertion itself failing), this must not hang ctest.
    auto future = std::async(std::launch::async, [] {
        auto vhost = oatpp::network::virtual_::Interface::obtainShared("hailo-ollama-error-handler-test");
        auto server_connection_provider = oatpp::network::virtual_::server::ConnectionProvider::createShared(vhost);
        auto client_connection_provider = oatpp::network::virtual_::client::ConnectionProvider::createShared(vhost);

        auto router = oatpp::web::server::HttpRouter::createShared();
        auto object_mapper = std::make_shared<oatpp::json::ObjectMapper>();
        object_mapper->serializerConfig().json.includeNullElements = false;
        router->addController(TestChatController::createShared(object_mapper));

        auto connection_handler = oatpp::web::server::HttpConnectionHandler::createShared(router);
        connection_handler->setErrorHandler(std::make_shared<OllamaErrorHandler>());

        oatpp::network::Server server(server_connection_provider, connection_handler);
        std::thread server_thread([&server] { server.run(); });

        const std::string body = R"({"model":"m","messages":[{"role":"user","content":"hi"}],"tools":"oops"})";
        const std::string request = "POST /api/chat HTTP/1.1\r\n"
            "Host: hailo-ollama-error-handler-test\r\n"
            "Content-Type: application/json\r\n"
            "Connection: close\r\n"
            "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;

        const std::string response = send_and_receive(client_connection_provider, request);

        server_connection_provider->stop();
        if (server.getStatus() == oatpp::network::Server::STATUS_RUNNING) {
            server.stop();
        }
        connection_handler->stop();
        server_thread.join();

        return response;
    });

    ASSERT_EQ(future.wait_for(std::chrono::seconds(15)), std::future_status::ready)
        << "integration test timed out setting up the in-process server/client -- see "
           "error_handler_test.cpp for the equivalent, lower-risk direct reproduction";

    const std::string response = future.get();
    ASSERT_FALSE(response.empty()) << "no response received from the in-process server";
    const std::string expected_status_line = "HTTP/1.1 400";
    EXPECT_EQ(response.compare(0, expected_status_line.size(), expected_status_line), 0)
        << "expected an HTTP 400 status line, got:\n" << response;
}
