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
// "[oatpp::...]" prefix identifying the internal component that failed. Since every such
// message originates from the request-body-to-DTO conversion (there is no other oatpp-internal
// code running at this point in request handling), this prefix is used to recognize the failure
// as a client error even when it isn't a MappingError instance.
bool looks_like_oatpp_internal_error(const std::string& message) {
    static const std::string prefix = "[oatpp::";
    return message.compare(0, prefix.size(), prefix) == 0;
}
}  // namespace

OllamaErrorHandler::OllamaErrorHandler():
    m_object_mapper(std::make_shared<oatpp::json::ObjectMapper>()) {}

std::shared_ptr<oat_http::outgoing::Response>
OllamaErrorHandler::handleError(const std::exception_ptr& exceptionPtr) {
    auto status = oat_http::Status::CODE_500;
    std::string message = "internal server error";

    try {
        if (exceptionPtr) {
            std::rethrow_exception(exceptionPtr);
        }
    } catch (const oatpp::data::mapping::MappingError& e) {
        // Thrown when a request body doesn't match the shape expected by its DTO
        // (e.g. a JSON array/object where a plain field was expected). Always a client error.
        status = oat_http::Status::CODE_400;
        message = std::string("invalid request body: ")
            + (e.what() != nullptr ? e.what() : "malformed JSON");
        OATPP_LOGw("OllamaErrorHandler", "Rejected malformed request body: {}", message);
    } catch (const oat_http::HttpError& e) {
        status = e.getInfo().status;
        const std::string what = e.what() != nullptr ? e.what() : "";
        message = !what.empty() ? what : std::string(status.description);
    } catch (const std::exception& e) {
        message = e.what() != nullptr ? e.what() : message;
        if (looks_like_oatpp_internal_error(message)) {
            status = oat_http::Status::CODE_400;
            message = "invalid request body: " + message;
            OATPP_LOGw("OllamaErrorHandler", "Rejected malformed request body: {}", message);
        } else {
            OATPP_LOGe("OllamaErrorHandler", "Unhandled exception while processing request: {}", message);
        }
    } catch (...) {
        OATPP_LOGe("OllamaErrorHandler", "Unhandled non-standard exception while processing request");
    }

    auto error_dto = ErrorResponse::createShared();
    error_dto->error = message;

    auto response = oat_http::outgoing::ResponseFactory::createResponse(status, error_dto, m_object_mapper);
    response->putHeader(oat_http::Header::CONTENT_TYPE, "application/json; charset=utf-8");
    return response;
}
