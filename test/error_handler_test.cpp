/**
 * Copyright (c) 2019-2025 Hailo Technologies Ltd. All rights reserved.
 * Distributed under the MIT license (https://opensource.org/licenses/MIT)
 **/
/**
 * @file error_handler_test.cpp
 * @brief Tests for OllamaErrorHandler: malformed request bodies must map to HTTP 400, never a
 * generic HTTP 500 straight from oatpp's default handler.
 *
 * oatpp's HttpProcessor never hands the error handler the original failure directly: any
 * exception raised while routing/handling a request (BODY_DTO mapping included) is caught and
 * rethrown as std::throw_with_nested(HttpServerError(request, "Error processing request")) --
 * see HttpProcessor::processRequest. A unit test that throws the original exception (e.g. a
 * MappingError) *unwrapped* does not reproduce that envelope and can pass while the real server
 * still returns a bare HTTP 500 for the same input. Every scenario below is therefore tested
 * both unwrapped and wrapped exactly as oatpp wraps it in production.
 **/

#include <exception>
#include <stdexcept>

#include <gtest/gtest.h>

#include <oatpp/data/mapping/ObjectMapper.hpp>
#include <oatpp/web/protocol/http/Http.hpp>
#include <oatpp/web/server/HttpServerError.hpp>

#include "controller/error_handler.hpp"

namespace {

// Throws `original` (preserving its exact concrete type -- a template taking a `const
// std::exception&` would slice it down to std::exception via make_exception_ptr, defeating the
// dynamic_cast-based classification this whole test file is trying to exercise) and wraps it
// exactly as oatpp's HttpProcessor does in production: std::throw_with_nested(HttpServerError).
template <typename Exception>
std::exception_ptr capture_nested(Exception&& original) {
    std::exception_ptr eptr;
    try {
        try {
            throw std::forward<Exception>(original);
        } catch (...) {
            std::throw_with_nested(oatpp::web::server::HttpServerError(nullptr, "Error processing request"));
        }
    } catch (...) {
        eptr = std::current_exception();
    }
    return eptr;
}

}  // namespace

// A malformed request body (e.g. `"tools": "not-an-array"`) makes oatpp throw a MappingError
// while converting the body into its DTO. That must become a controlled HTTP 400, matching the
// "Node is NOT a STRING" bug report: never a bare oatpp HTTP 500.
TEST(OllamaErrorHandlerTest, MappingErrorBecomesControlled400) {
    OllamaErrorHandler handler;

    std::exception_ptr eptr;
    try {
        oatpp::data::mapping::ErrorStack stack;
        stack.push("[oatpp::data::mapping::TreeToObjectMapper::mapString()]: Node is NOT a STRING");
        throw oatpp::data::mapping::MappingError(std::move(stack));
    } catch (...) {
        eptr = std::current_exception();
    }

    const auto response = handler.handleError(eptr);
    ASSERT_TRUE(response);
    EXPECT_EQ(response->getStatus().code, 400);
}

// Same as above, but reproducing the real envelope oatpp's HttpProcessor puts around it:
// std::throw_with_nested(HttpServerError(...)). This is the exact reproduction that a live
// server returns for a real `curl .../api/chat -d '{"tools": "oops", ...}'` request.
TEST(OllamaErrorHandlerTest, NestedMappingErrorInHttpServerErrorBecomes400) {
    OllamaErrorHandler handler;

    oatpp::data::mapping::ErrorStack stack;
    stack.push("[oatpp::data::mapping::TreeToObjectMapper::mapString()]: Node is NOT a STRING");
    const auto eptr = capture_nested(oatpp::data::mapping::MappingError(std::move(stack)));

    const auto response = handler.handleError(eptr);
    ASSERT_TRUE(response);
    EXPECT_EQ(response->getStatus().code, 400);
}

// Not every malformed-body failure comes wrapped in a MappingError: some oatpp-internal mapping
// paths (e.g. iterating children of a JSON node that isn't an array/object where one was
// expected) throw a plain std::runtime_error, but still consistently prefix the message with
// "[oatpp::...]". That must be recognized and mapped to HTTP 400 too, not just typed
// MappingError instances -- this is exactly what a real "tools": "not-an-array" request hits.
TEST(OllamaErrorHandlerTest, RawOatppInternalErrorBecomesControlled400) {
    OllamaErrorHandler handler;

    std::exception_ptr eptr;
    try {
        throw std::runtime_error(
            "[oatpp::data::mapping::TreeChildrenOperator::TreeChildrenOperator()]: Node type is NOT suppoerted");
    } catch (...) {
        eptr = std::current_exception();
    }

    const auto response = handler.handleError(eptr);
    ASSERT_TRUE(response);
    EXPECT_EQ(response->getStatus().code, 400);
}

// Same raw oatpp-internal error, wrapped in the real HttpServerError envelope -- this is the
// exact shape a live server produces for `"tools": "oops"` (a string where a tools array was
// expected), which is the case this whole fix targets.
TEST(OllamaErrorHandlerTest, NestedRawOatppInternalErrorBecomes400) {
    OllamaErrorHandler handler;

    const auto eptr = capture_nested(std::runtime_error(
        "[oatpp::data::mapping::TreeChildrenOperator::TreeChildrenOperator()]: Node type is NOT suppoerted"));

    const auto response = handler.handleError(eptr);
    ASSERT_TRUE(response);
    EXPECT_EQ(response->getStatus().code, 400);
}

// A genuine internal/hardware failure (anything that isn't a body-mapping error) must still be
// reported as HTTP 500 -- this handler must not mask real server errors as client errors.
TEST(OllamaErrorHandlerTest, GenericExceptionStaysInternalError) {
    OllamaErrorHandler handler;

    std::exception_ptr eptr;
    try {
        throw std::runtime_error("hardware failure");
    } catch (...) {
        eptr = std::current_exception();
    }

    const auto response = handler.handleError(eptr);
    ASSERT_TRUE(response);
    EXPECT_EQ(response->getStatus().code, 500);
}

// Same generic failure, wrapped as it would be in production: must still stay HTTP 500, i.e.
// the recursive unwrapping must not accidentally reclassify unrelated internal errors as 400.
TEST(OllamaErrorHandlerTest, NestedGenericExceptionStaysInternalError) {
    OllamaErrorHandler handler;

    const auto eptr = capture_nested(std::runtime_error("hardware failure"));

    const auto response = handler.handleError(eptr);
    ASSERT_TRUE(response);
    EXPECT_EQ(response->getStatus().code, 500);
}

// An already-controlled oatpp HttpError (e.g. raised deliberately with a specific status) must
// keep its own status code rather than being flattened to 500 or 400.
TEST(OllamaErrorHandlerTest, HttpErrorStatusIsPreserved) {
    OllamaErrorHandler handler;

    std::exception_ptr eptr;
    try {
        throw oatpp::web::protocol::http::HttpError(oatpp::web::protocol::http::Status::CODE_404, "model not found");
    } catch (...) {
        eptr = std::current_exception();
    }

    const auto response = handler.handleError(eptr);
    ASSERT_TRUE(response);
    EXPECT_EQ(response->getStatus().code, 404);
}

// Same, wrapped in the real HttpServerError envelope.
TEST(OllamaErrorHandlerTest, NestedHttpErrorStatusIsPreserved) {
    OllamaErrorHandler handler;

    const auto eptr = capture_nested(
        oatpp::web::protocol::http::HttpError(oatpp::web::protocol::http::Status::CODE_404, "model not found"));

    const auto response = handler.handleError(eptr);
    ASSERT_TRUE(response);
    EXPECT_EQ(response->getStatus().code, 404);
}
