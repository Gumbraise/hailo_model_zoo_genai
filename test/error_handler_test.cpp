/**
 * Copyright (c) 2019-2025 Hailo Technologies Ltd. All rights reserved.
 * Distributed under the MIT license (https://opensource.org/licenses/MIT)
 **/
/**
 * @file error_handler_test.cpp
 * @brief Tests for OllamaErrorHandler: malformed request bodies must map to HTTP 400, never a
 * generic HTTP 500 straight from oatpp's default handler.
 **/

#include <exception>
#include <stdexcept>

#include <gtest/gtest.h>

#include <oatpp/data/mapping/ObjectMapper.hpp>
#include <oatpp/web/protocol/http/Http.hpp>

#include "controller/error_handler.hpp"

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
