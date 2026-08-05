/**
 * Copyright (c) 2019-2025 Hailo Technologies Ltd. All rights reserved.
 * Distributed under the MIT license (https://opensource.org/licenses/MIT)
 **/
/**
 * @file error_handler.cpp
 * @brief OllamaErrorHandler implementation
 **/

#include "controller/error_handler.hpp"

#include <string>

#include <oatpp/base/Log.hpp>
#include <oatpp/json/ObjectMapper.hpp>
#include <oatpp/web/protocol/http/Http.hpp>
#include <oatpp/web/protocol/http/outgoing/ResponseFactory.hpp>

#include "dto/DTOs.hpp"

namespace {
namespace oat_http = oatpp::web::protocol::http;

// oatpp's own internal mapping/tree code does not always wrap a malformed-body failure in
// oatpp::data::mapping::MappingError: some paths (e.g. iterating children of a JSON node that
// isn't an array/object where one was expected -- see TreeChildrenOperator) throw a plain
// std::runtime_error instead, while still consistently formatting the message with an
// "[oatpp::...]" prefix identifying the internal component that failed.
bool looks_like_oatpp_internal_error(const std::string& message) {
    static const std::string prefix = "[oatpp::";
    return message.compare(0, prefix.size(), prefix) == 0;
}

struct Classification {
    oat_http::Status status = oat_http::Status::CODE_500;
    std::string message = "internal server error";
};

// oatpp's HttpProcessor never hands handleError() the original failure directly: any exception
// raised while routing/handling a request -- including request-body-to-DTO mapping, which is
// where a "tools" type mismatch surfaces -- is caught and rethrown as
// std::throw_with_nested(HttpServerError(request, "Error processing request")). So the
// exception this handler receives is always that generic wrapper; the real cause (e.g. a
// MappingError) sits one level down as its nested exception. Recurse to the innermost exception
// in the chain before classifying, since that is always where the actual, specific failure
// lives; only fall back to a frame's own message once there is nothing left to unwrap.
Classification classify(const std::exception& e) {
    try {
        std::rethrow_if_nested(e);
    } catch (const std::exception& nested) {
        return classify(nested);
    } catch (...) {
        // Non-standard nested exception: nothing more specific to learn, classify this frame.
    }

    Classification result;

    if (const auto* mapping_error = dynamic_cast<const oatpp::data::mapping::MappingError*>(&e)) {
        result.status = oat_http::Status::CODE_400;
        result.message = std::string("invalid request body: ")
            + (mapping_error->what() != nullptr ? mapping_error->what() : "malformed JSON");
        return result;
    }

    const std::string what = e.what() != nullptr ? e.what() : "";
    if (looks_like_oatpp_internal_error(what)) {
        result.status = oat_http::Status::CODE_400;
        result.message = "invalid request body: " + what;
        return result;
    }

    if (const auto* http_error = dynamic_cast<const oat_http::HttpError*>(&e)) {
        result.status = http_error->getInfo().status;
        result.message = !what.empty() ? what : std::string(result.status.description);
        return result;
    }

    result.status = oat_http::Status::CODE_500;
    result.message = !what.empty() ? what : "internal server error";
    return result;
}
}  // namespace

OllamaErrorHandler::OllamaErrorHandler():
    m_object_mapper(std::make_shared<oatpp::json::ObjectMapper>()) {}

std::shared_ptr<oat_http::outgoing::Response>
OllamaErrorHandler::handleError(const std::exception_ptr& exceptionPtr) {
    Classification result;

    try {
        if (exceptionPtr) {
            std::rethrow_exception(exceptionPtr);
        }
    } catch (const std::exception& e) {
        result = classify(e);
    } catch (...) {
        result.message = "unknown internal error";
    }

    if (result.status == oat_http::Status::CODE_400) {
        OATPP_LOGw("OllamaErrorHandler", "Rejected malformed request body: {}", result.message);
    } else if (result.status.code >= 500) {
        OATPP_LOGe("OllamaErrorHandler", "Unhandled exception while processing request: {}", result.message);
    }

    auto error_dto = ErrorResponse::createShared();
    error_dto->error = result.message;

    auto response = oat_http::outgoing::ResponseFactory::createResponse(result.status, error_dto, m_object_mapper);
    response->putHeader(oat_http::Header::CONTENT_TYPE, "application/json; charset=utf-8");
    return response;
}
