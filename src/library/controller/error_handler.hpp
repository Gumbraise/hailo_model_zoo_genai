/**
 * Copyright (c) 2019-2025 Hailo Technologies Ltd. All rights reserved.
 * Distributed under the MIT license (https://opensource.org/licenses/MIT)
 **/
/**
 * @file error_handler.hpp
 * @brief Custom HTTP error handler turning request-parsing failures into controlled responses
 **/

#pragma once

#include <exception>
#include <memory>

#include <oatpp/data/mapping/ObjectMapper.hpp>
#include <oatpp/web/protocol/http/outgoing/Response.hpp>
#include <oatpp/web/server/handler/ErrorHandler.hpp>

/**
 * Error handler installed on the HTTP connection handler.
 *
 * By default, oatpp turns *any* uncaught exception (including a request body that fails to
 * deserialize into its DTO, e.g. a field with the wrong JSON type) into a generic HTTP 500
 * response containing an internal stack trace. That is correct for genuine server-side
 * failures, but wrong for malformed client input: a bad request should be reported as such.
 *
 * This handler recognizes oatpp::data::mapping::MappingError (thrown while mapping a request
 * body onto a DTO) and oatpp HttpError (already-controlled protocol errors) and reports them
 * with their proper status code and a clean JSON body. Any other exception is treated as a
 * genuine internal error and still reported as HTTP 500, but with the same clean JSON shape
 * instead of oatpp's default plain-text stack trace.
 */
class OllamaErrorHandler: public oatpp::web::server::handler::ErrorHandler {
  public:
    OllamaErrorHandler();

    std::shared_ptr<oatpp::web::protocol::http::outgoing::Response>
    handleError(const std::exception_ptr& exceptionPtr) override;

  private:
    std::shared_ptr<oatpp::data::mapping::ObjectMapper> m_object_mapper;
};
