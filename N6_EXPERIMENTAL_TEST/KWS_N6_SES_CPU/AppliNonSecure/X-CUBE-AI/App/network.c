/**
  ******************************************************************************
  * @file    network.c
  * @author  AST Embedded Analytics Research Platform
  * @date    2026-05-29T17:06:06+0300
  * @brief   AI Tool Automatic Code Generator for Embedded NN computing
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  ******************************************************************************
  */

#include "ai_lite_inspect.h"
#include "ai_platform_interface.h"
#include "layers.h"
#include "core_convert.h"
#include "network.h"
#include "network_details.h"
#include "network_data.h"
#include "stai_events.h"

#include "lite_operators.h"

#include "ai_lite_inspect.h"
/*****************************************************************************/
#define STAI_INTERNAL_API_MAJOR               (1)
#define STAI_INTERNAL_API_MINOR               (0)
#define STAI_INTERNAL_API_MICRO               (0)

#define STAI_MAGIC                            (0xB1C00100)

/*****************************************************************************/
#define _STAI_CONCAT_ARG(a, b)     a ## b
#define STAI_CONCAT(a, b)         _STAI_CONCAT_ARG(a, b)

/*!  STAI_CAST SECTION                       *********************************/
#define STAI_CAST(type, expr) \
  ((type)(expr))


/*****************************************************************************/
#define STAI_SIZE(_size) \
  ((stai_size)(_size))

/*****************************************************************************/
#define STAI_INIT_BUFFER(_flags, _size, _address) \
  { \
    .size = (_size), \
    .address = (uintptr_t)(_address), \
    .flags = (_flags), \
  }

#define STAI_INIT_TENSOR(_name, _flags, _fmt, _size_bytes, _shape, _scale, _zeropoint) \
  { \
    .size_bytes = (_size_bytes), \
    .flags = (_flags), \
    .format = (stai_format)(_fmt), \
    .shape = STAI_PACK(_shape), \
    .scale = STAI_PACK(_scale), \
    .zeropoint = STAI_PACK(_zeropoint), \
    .name = (_name) \
  }

#define STAI_INIT_ARRAY(_size, _ptr) \
  { .size = STAI_SIZE(_size), .data = STAI_PACK(_ptr) }


#define STAI_CAST_ARRAY(_type, _size, _ptr) \
  { .size = STAI_SIZE(_size), .data = (_type)STAI_PACK(_ptr) }


#define STAI_DECLARE_ARRAY(_type, _size, ...) \
  { .size = STAI_SIZE(_size), .data = (_type[_size]) { STAI_PACK(__VA_ARGS__) } }


#define STAI_EMPTY_ARRAY() \
  { .size = 0, .data = NULL }


#define STAI_INIT_VERSION(_major, _minor, _micro) \
  { .major = (_major), .minor = (_minor), .micro = (_micro), .reserved = 0x0 }

/*****************************************************************************/
/**  Getters and setters  **/

#define STAI_GET_ARRAY_SIZE(nd_array) \
  (nd_array.size)


#define STAI_GET_ARRAY_ELEM(nd_array, pos) \
  (nd_array.data[(pos)])

#define _STAI_SET_ERROR(net_ctx, cond, value, exit) { \
  if (!(net_ctx)) { return STAI_ERROR_NETWORK_INVALID_CONTEXT_HANDLE; } \
  if (((uintptr_t)net_ctx) & (_STAI_CONTEXT_ALIGNMENT-1)) { return STAI_ERROR_NETWORK_INVALID_CONTEXT_ALIGNMENT; } \
  if (((value) >= STAI_ERROR_GENERIC) && (cond)) { \
    if ((net_ctx)->_return_code == STAI_SUCCESS) { \
      (net_ctx)->_return_code = (value); \
    } \
    return (exit); \
  } \
}

/*****************************************************************************/
/* TODO REMOVE THESE TWO MACROS */
#define STAI_EVENT_NODE_START_CB
#define STAI_EVENT_NODE_STOP_CB

#ifdef STAI_EVENT_NODE_START_CB
#ifndef _STAI_NETWORK_EVENT_NODE_START_CB
  #define _STAI_NETWORK_EVENT_NODE_START_CB(_node_id, _buffers_size, ...) \
  if (net_ctx->_callback) { \
    const stai_event_node_start_stop _start_event = { \
      .node_id=(_node_id), \
      .buffers={ \
        .size=(_buffers_size), \
        .data=(stai_ptr const*)(const stai_ptr[_buffers_size])STAI_PACK(__VA_ARGS__) \
      } \
    }; \
    net_ctx->_callback(net_ctx->_callback_cookie, STAI_EVENT_NODE_START, (const void*)&_start_event); \
  }
#endif
#else
  #define _STAI_NETWORK_EVENT_NODE_START_CB(_node_id, _buffers_size, ...) \
    do { /* _STAI_NETWORK_EVENT_NODE_START_CB() */ } while(0);
#endif      /* STAI_EVENT_NODE_START_CB */

#ifdef STAI_EVENT_NODE_STOP_CB
#ifndef _STAI_NETWORK_EVENT_NODE_STOP_CB
  #define _STAI_NETWORK_EVENT_NODE_STOP_CB(_node_id, _buffers_size, ...) \
  if (net_ctx->_callback) { \
    const stai_event_node_start_stop _stop_event = { \
      .node_id=(_node_id), \
      .buffers={ \
        .size=(_buffers_size), \
        .data=(stai_ptr const*)(stai_ptr[_buffers_size])STAI_PACK(__VA_ARGS__) \
      } \
    }; \
    net_ctx->_callback(net_ctx->_callback_cookie, STAI_EVENT_NODE_STOP, (const void*)&_stop_event); \
  }
#endif
#else
  #define _STAI_NETWORK_EVENT_NODE_STOP_CB(_node_id, _buffers_size, ...) \
    do { /* _STAI_NETWORK_EVENT_NODE_STOP_CB() */ } while(0);
#endif      /* STAI_EVENT_NODE_STOP_CB */


/*****************************************************************************/
#define _STAI_NETWORK_MODEL_SIGNATURE     "0x13b01b2ec5a17a276eae090e3525bca3"
#define _STAI_NETWORK_DATETIME            "2026-05-29T17:06:06+0300"
#define _STAI_NETWORK_COMPILE_DATETIME    __DATE__ " " __TIME__

#define _STAI_CONTEXT_ALIGNMENT        STAI_NETWORK_CONTEXT_ALIGNMENT

/*****************************************************************************/
#define g_network_activations_1     (NULL)




#if defined(HAVE_NETWORK_INFO)
/*****************************************************************************/
static const stai_network_info g_network_info = {
  .model_signature = _STAI_NETWORK_MODEL_SIGNATURE,
  .c_compile_datetime = _STAI_NETWORK_COMPILE_DATETIME,
  .c_model_name = STAI_NETWORK_MODEL_NAME,
  .c_model_datetime = _STAI_NETWORK_DATETIME,
  .c_model_signature = 0x0,
  .runtime_version = STAI_INIT_VERSION(12, 0, 0),
  .tool_version = STAI_INIT_VERSION(4, 0, 0),
  .api_version = STAI_INIT_VERSION(1, 0, 0),
  .n_macc = STAI_NETWORK_MACC_NUM,
  .n_nodes = STAI_NETWORK_NODES_NUM,
  .flags = STAI_NETWORK_FLAGS,
  .n_inputs = STAI_NETWORK_IN_NUM,
  .n_outputs = STAI_NETWORK_OUT_NUM,
  .n_activations = STAI_NETWORK_ACTIVATIONS_NUM,
  .n_weights = STAI_NETWORK_WEIGHTS_NUM,
  .n_states = STAI_NETWORK_STATES_NUM,
  .inputs = (stai_tensor[STAI_NETWORK_IN_NUM]) {
    STAI_INIT_TENSOR(
      STAI_NETWORK_IN_1_NAME,
      STAI_NETWORK_IN_1_FLAGS,
      STAI_NETWORK_IN_1_FORMAT,
      STAI_NETWORK_IN_1_SIZE_BYTES,
      STAI_DECLARE_ARRAY(int32_t, 3, 1, 101, 40),
      STAI_DECLARE_ARRAY(float, 1, 0.021429017186164856f),
      STAI_DECLARE_ARRAY(int16_t, 1, -44)),
    },
    .outputs = (stai_tensor[STAI_NETWORK_OUT_NUM]) {
    STAI_INIT_TENSOR(
      STAI_NETWORK_OUT_1_NAME,
      STAI_NETWORK_OUT_1_FLAGS,
      STAI_NETWORK_OUT_1_FORMAT,
      STAI_NETWORK_OUT_1_SIZE_BYTES,
      STAI_DECLARE_ARRAY(int32_t, 2, 1, 12),
      STAI_DECLARE_ARRAY(float, 1, 0.00390625f),
      STAI_DECLARE_ARRAY(int16_t, 1, -128)),
    },
  .activations = (stai_tensor[STAI_NETWORK_ACTIVATIONS_NUM]) {
    STAI_INIT_TENSOR(
      (NULL),
      STAI_NETWORK_ACTIVATION_1_FLAGS,
      STAI_FORMAT_U8,
      STAI_NETWORK_ACTIVATION_1_SIZE_BYTES,
      STAI_DECLARE_ARRAY(int32_t, 1, 7024),
      STAI_EMPTY_ARRAY(),
      STAI_EMPTY_ARRAY()),
    },
  .weights = (stai_tensor[STAI_NETWORK_WEIGHTS_NUM]) {
    STAI_INIT_TENSOR(
      (NULL),
      STAI_NETWORK_WEIGHT_1_FLAGS,
      STAI_FORMAT_U8,
      STAI_NETWORK_WEIGHT_1_SIZE_BYTES,
      STAI_DECLARE_ARRAY(int32_t, 1, 26320),
      STAI_EMPTY_ARRAY(),
      STAI_EMPTY_ARRAY()),
    },

  .states = NULL
};
#endif

#define _STAI_CONTEXT_ACQUIRE(_net_ctx, _net_handle) \
  _stai_network_context* _net_ctx = (_stai_network_context*)(_net_handle); \
  STAI_ASSERT(_net_ctx != NULL) \
  _STAI_SET_ERROR(_net_ctx, _net_ctx->_magic != STAI_MAGIC, \
                  STAI_ERROR_NETWORK_INVALID_CONTEXT_HANDLE, _net_ctx->_return_code)


/*****************************************************************************/
static
void _stai_network_check(_stai_network_context* net_ctx)
{
  stai_size idx;

// Check activations status
  for (idx=0; idx<STAI_NETWORK_ACTIVATIONS_NUM; idx++) {
    if (net_ctx->_activations[idx] == NULL) break;
  }
  net_ctx->_flags |= (idx == STAI_NETWORK_ACTIVATIONS_NUM) ? STAI_FLAG_ACTIVATIONS : STAI_FLAG_NONE;
// Check inputs status
  for (idx=0; idx<STAI_NETWORK_IN_NUM; idx++) {
    if (net_ctx->_inputs[idx] == NULL) break;
  }
  net_ctx->_flags |= (idx == STAI_NETWORK_IN_NUM) ? STAI_FLAG_INPUTS : STAI_FLAG_NONE;

  // Check outputs status
  for (idx=0; idx<STAI_NETWORK_OUT_NUM; idx++) {
    if (net_ctx->_outputs[idx] == NULL) break;
  }
  net_ctx->_flags |= (idx == STAI_NETWORK_OUT_NUM) ? STAI_FLAG_OUTPUTS : STAI_FLAG_NONE;

// Check weights status
  for (idx=0; idx<STAI_NETWORK_WEIGHTS_NUM; idx++) {
    if (net_ctx->_weights[idx] == NULL) break;
  }
  net_ctx->_flags |= (idx == STAI_NETWORK_WEIGHTS_NUM) ? STAI_FLAG_WEIGHTS : STAI_FLAG_NONE;
STAI_PRINT("  [_stai_network_check] flags: 0x%08x\n", net_ctx->_flags)
}


/*****************************************************************************/
STAI_API_ENTRY
stai_return_code stai_network_init(
  stai_network* network)
{
  /* Memory where to store internal context is provided by applications as a raw byte buffer */
  _stai_network_context* net_ctx = (_stai_network_context*)(network);
  net_ctx->_return_code = STAI_SUCCESS;
  STAI_PRINT("[Entering Network Init] network(%p) context_size(%d)\n", net_ctx, (int32_t)sizeof(_stai_network_context))

  _STAI_SET_ERROR(net_ctx, STAI_NETWORK_CONTEXT_SIZE != sizeof(_stai_network_context),
                 STAI_ERROR_NETWORK_INVALID_CONTEXT_SIZE, net_ctx->_return_code)

  {
    const _stai_network_context _network_context = {
      ._magic = STAI_MAGIC,
      ._signature = STAI_NETWORK_MODEL_SIGNATURE,
      ._flags = STAI_NETWORK_FLAGS,
      ._return_code = STAI_SUCCESS,
      ._callback = NULL,
      ._callback_cookie = NULL,
      ._activations = {
      (stai_ptr)g_network_activations_1
      },
      ._weights = {
      (stai_ptr)g_network_weights_array
      },
      ._inputs = {
    NULL},
      ._outputs = {
    NULL},
    };

    // Deep copy of internal context to opaque buffer provided by app
    *net_ctx = _network_context;

    _stai_network_check(net_ctx);
  }

  return net_ctx->_return_code;
}


STAI_API_ENTRY
stai_return_code stai_network_deinit(
  stai_network* network)
{
  _STAI_CONTEXT_ACQUIRE(net_ctx, network)

  /*  Reset flags to initial state  */
  net_ctx->_flags = STAI_NETWORK_FLAGS;
  return net_ctx->_return_code;
}

/*****************************************************************************/



/* Int quant #0 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(conv2d_7_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.09187043458223343f),
    AI_PACK_INTQ_ZP(-6)))

/* Int quant #1 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(conv2d_8_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.05566877871751785f),
    AI_PACK_INTQ_ZP(5)))

/* Int quant #2 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(eltwise_9_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.04797925055027008f),
    AI_PACK_INTQ_ZP(-128)))

/* Int quant #3 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(conv2d_18_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.08428774029016495f),
    AI_PACK_INTQ_ZP(1)))

/* Int quant #4 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(conv2d_19_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.06355226039886475f),
    AI_PACK_INTQ_ZP(11)))

/* Int quant #5 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(eltwise_20_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.03821671009063721f),
    AI_PACK_INTQ_ZP(-128)))

/* Int quant #6 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(conv2d_29_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.1945708990097046f),
    AI_PACK_INTQ_ZP(-30)))

/* Int quant #7 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(conv2d_30_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.08382745087146759f),
    AI_PACK_INTQ_ZP(-23)))

/* Int quant #8 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(eltwise_31_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.11979284882545471f),
    AI_PACK_INTQ_ZP(-128)))

/* Int quant #9 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(pool_33_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.021098244935274124f),
    AI_PACK_INTQ_ZP(-128)))

/* Int quant #10 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(gemm_34_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.31717437505722046f),
    AI_PACK_INTQ_ZP(37)))

/* Int quant #11 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(gemm_34_weights_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 12,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.010063654743134975f, 0.011221961118280888f, 0.014085566624999046f, 0.00982948299497366f, 0.009547502733767033f, 0.009849635884165764f, 0.009757502935826778f, 0.009798376820981503f, 0.009440945461392403f, 0.009848970919847488f, 0.00956200622022152f, 0.013496766798198223f),
    AI_PACK_INTQ_ZP(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)))



/* Array#0 */
AI_ARRAY_OBJ_DECLARE(
  conv2d_7_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 2424, AI_STATIC)

/* Array#1 */
AI_ARRAY_OBJ_DECLARE(
  conv2d_8_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 2424, AI_STATIC)

/* Array#2 */
AI_ARRAY_OBJ_DECLARE(
  eltwise_9_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 2424, AI_STATIC)

/* Array#3 */
AI_ARRAY_OBJ_DECLARE(
  conv2d_18_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 1600, AI_STATIC)

/* Array#4 */
AI_ARRAY_OBJ_DECLARE(
  conv2d_19_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 1600, AI_STATIC)

/* Array#5 */
AI_ARRAY_OBJ_DECLARE(
  eltwise_20_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 1600, AI_STATIC)

/* Array#6 */
AI_ARRAY_OBJ_DECLARE(
  conv2d_29_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 1200, AI_STATIC)

/* Array#7 */
AI_ARRAY_OBJ_DECLARE(
  conv2d_30_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 1200, AI_STATIC)

/* Array#8 */
AI_ARRAY_OBJ_DECLARE(
  eltwise_31_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 1200, AI_STATIC)

/* Array#9 */
AI_ARRAY_OBJ_DECLARE(
  pool_33_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 48, AI_STATIC)

/* Array#10 */
AI_ARRAY_OBJ_DECLARE(
  gemm_34_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 12, AI_STATIC)

/* Array#11 */
AI_ARRAY_OBJ_DECLARE(
  gemm_34_weights_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 576, AI_STATIC)

/* Array#12 */
AI_ARRAY_OBJ_DECLARE(
  gemm_34_bias_array, AI_ARRAY_FORMAT_S32,
  NULL, NULL, 12, AI_STATIC)

/* Array#13 */
AI_ARRAY_OBJ_DECLARE(
  gemm_34_scratch0_array, AI_ARRAY_FORMAT_S16,
  NULL, NULL, 72, AI_STATIC)



/* Tensor #0 */
AI_TENSOR_OBJ_DECLARE(
  conv2d_7_output, AI_STATIC,
  39, 0x1,
  AI_SHAPE_INIT(4, 1, 24, 101, 1), AI_STRIDE_INIT(4, 1, 1, 24, 2424),
  1, &conv2d_7_output_array, &conv2d_7_output_array_intq)

/* Tensor #1 */
AI_TENSOR_OBJ_DECLARE(
  conv2d_8_output, AI_STATIC,
  44, 0x1,
  AI_SHAPE_INIT(4, 1, 24, 101, 1), AI_STRIDE_INIT(4, 1, 1, 24, 2424),
  1, &conv2d_8_output_array, &conv2d_8_output_array_intq)

/* Tensor #2 */
AI_TENSOR_OBJ_DECLARE(
  eltwise_9_output, AI_STATIC,
  50, 0x1,
  AI_SHAPE_INIT(4, 1, 24, 101, 1), AI_STRIDE_INIT(4, 1, 1, 24, 2424),
  1, &eltwise_9_output_array, &eltwise_9_output_array_intq)

/* Tensor #3 */
AI_TENSOR_OBJ_DECLARE(
  conv2d_18_output, AI_STATIC,
  6, 0x1,
  AI_SHAPE_INIT(4, 1, 32, 50, 1), AI_STRIDE_INIT(4, 1, 1, 32, 1600),
  1, &conv2d_18_output_array, &conv2d_18_output_array_intq)

/* Tensor #4 */
AI_TENSOR_OBJ_DECLARE(
  conv2d_19_output, AI_STATIC,
  11, 0x1,
  AI_SHAPE_INIT(4, 1, 32, 50, 1), AI_STRIDE_INIT(4, 1, 1, 32, 1600),
  1, &conv2d_19_output_array, &conv2d_19_output_array_intq)

/* Tensor #5 */
AI_TENSOR_OBJ_DECLARE(
  eltwise_20_output, AI_STATIC,
  47, 0x1,
  AI_SHAPE_INIT(4, 1, 32, 50, 1), AI_STRIDE_INIT(4, 1, 1, 32, 1600),
  1, &eltwise_20_output_array, &eltwise_20_output_array_intq)

/* Tensor #6 */
AI_TENSOR_OBJ_DECLARE(
  conv2d_29_output, AI_STATIC,
  25, 0x1,
  AI_SHAPE_INIT(4, 1, 48, 25, 1), AI_STRIDE_INIT(4, 1, 1, 48, 1200),
  1, &conv2d_29_output_array, &conv2d_29_output_array_intq)

/* Tensor #7 */
AI_TENSOR_OBJ_DECLARE(
  conv2d_30_output, AI_STATIC,
  30, 0x1,
  AI_SHAPE_INIT(4, 1, 48, 25, 1), AI_STRIDE_INIT(4, 1, 1, 48, 1200),
  1, &conv2d_30_output_array, &conv2d_30_output_array_intq)

/* Tensor #8 */
AI_TENSOR_OBJ_DECLARE(
  eltwise_31_output, AI_STATIC,
  48, 0x1,
  AI_SHAPE_INIT(4, 1, 48, 25, 1), AI_STRIDE_INIT(4, 1, 1, 48, 1200),
  1, &eltwise_31_output_array, &eltwise_31_output_array_intq)

/* Tensor #9 */
AI_TENSOR_OBJ_DECLARE(
  eltwise_31_output0, AI_STATIC,
  49, 0x1,
  AI_SHAPE_INIT(4, 1, 48, 1, 25), AI_STRIDE_INIT(4, 1, 1, 48, 48),
  1, &eltwise_31_output_array, &eltwise_31_output_array_intq)

/* Tensor #10 */
AI_TENSOR_OBJ_DECLARE(
  pool_33_output, AI_STATIC,
  59, 0x1,
  AI_SHAPE_INIT(4, 1, 48, 1, 1), AI_STRIDE_INIT(4, 1, 1, 48, 48),
  1, &pool_33_output_array, &pool_33_output_array_intq)

/* Tensor #11 */
AI_TENSOR_OBJ_DECLARE(
  gemm_34_bias, AI_STATIC,
  51, 0x0,
  AI_SHAPE_INIT(4, 1, 12, 1, 1), AI_STRIDE_INIT(4, 4, 4, 48, 48),
  1, &gemm_34_bias_array, NULL)

/* Tensor #12 */
AI_TENSOR_OBJ_DECLARE(
  gemm_34_output, AI_STATIC,
  52, 0x1,
  AI_SHAPE_INIT(4, 1, 12, 1, 1), AI_STRIDE_INIT(4, 1, 1, 12, 12),
  1, &gemm_34_output_array, &gemm_34_output_array_intq)

/* Tensor #13 */
AI_TENSOR_OBJ_DECLARE(
  gemm_34_scratch0, AI_STATIC,
  53, 0x0,
  AI_SHAPE_INIT(4, 1, 72, 1, 1), AI_STRIDE_INIT(4, 2, 2, 144, 144),
  1, &gemm_34_scratch0_array, NULL)

/* Tensor #14 */
AI_TENSOR_OBJ_DECLARE(
  gemm_34_weights, AI_STATIC,
  54, 0x1,
  AI_SHAPE_INIT(4, 48, 12, 1, 1), AI_STRIDE_INIT(4, 1, 48, 576, 576),
  1, &gemm_34_weights_array, &gemm_34_weights_array_intq)


AI_TENSOR_CHAIN_OBJ_DECLARE(
  eltwise_9_chain, AI_STATIC_CONST, 4,
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 2, &conv2d_7_output, &conv2d_8_output),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &eltwise_9_output),
  AI_TENSOR_LIST_OBJ_EMPTY,
  AI_TENSOR_LIST_OBJ_EMPTY
)

AI_LAYER_OBJ_DECLARE(
  eltwise_9_layer, 9,
  ELTWISE_INTEGER_TYPE, 0x0, NULL,
  eltwise_integer, forward_eltwise_integer_INT8,
  &eltwise_9_chain,
  NULL, &eltwise_9_layer, AI_STATIC, 
  .operation = ai_sum_f32, 
  .buffer_operation = ai_sum_buffer_INT8, 
)

AI_TENSOR_CHAIN_OBJ_DECLARE(
  eltwise_20_chain, AI_STATIC_CONST, 4,
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 2, &conv2d_18_output, &conv2d_19_output),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &eltwise_20_output),
  AI_TENSOR_LIST_OBJ_EMPTY,
  AI_TENSOR_LIST_OBJ_EMPTY
)

AI_LAYER_OBJ_DECLARE(
  eltwise_20_layer, 20,
  ELTWISE_INTEGER_TYPE, 0x0, NULL,
  eltwise_integer, forward_eltwise_integer_INT8,
  &eltwise_20_chain,
  NULL, &eltwise_20_layer, AI_STATIC, 
  .operation = ai_sum_f32, 
  .buffer_operation = ai_sum_buffer_INT8, 
)

AI_TENSOR_CHAIN_OBJ_DECLARE(
  eltwise_31_chain, AI_STATIC_CONST, 4,
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 2, &conv2d_29_output, &conv2d_30_output),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &eltwise_31_output),
  AI_TENSOR_LIST_OBJ_EMPTY,
  AI_TENSOR_LIST_OBJ_EMPTY
)

AI_LAYER_OBJ_DECLARE(
  eltwise_31_layer, 31,
  ELTWISE_INTEGER_TYPE, 0x0, NULL,
  eltwise_integer, forward_eltwise_integer_INT8,
  &eltwise_31_chain,
  NULL, &eltwise_31_layer, AI_STATIC, 
  .operation = ai_sum_f32, 
  .buffer_operation = ai_sum_buffer_INT8, 
)

AI_TENSOR_CHAIN_OBJ_DECLARE(
  pool_33_chain, AI_STATIC_CONST, 4,
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &eltwise_31_output0),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &pool_33_output),
  AI_TENSOR_LIST_OBJ_EMPTY,
  AI_TENSOR_LIST_OBJ_EMPTY
)

AI_LAYER_OBJ_DECLARE(
  pool_33_layer, 33,
  POOL_TYPE, 0x0, NULL,
  pool, forward_ap_integer_INT8,
  &pool_33_chain,
  NULL, &pool_33_layer, AI_STATIC, 
  .pool_size = AI_SHAPE_2D_INIT(1, 25), 
  .pool_stride = AI_SHAPE_2D_INIT(1, 25), 
  .pool_pad = AI_SHAPE_INIT(4, 0, 0, 0, 0), 
)

AI_TENSOR_CHAIN_OBJ_DECLARE(
  gemm_34_chain, AI_STATIC_CONST, 4,
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &pool_33_output),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_34_output),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 2, &gemm_34_weights, &gemm_34_bias),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_34_scratch0)
)

AI_LAYER_OBJ_DECLARE(
  gemm_34_layer, 34,
  DENSE_TYPE, 0x0, NULL,
  dense, forward_dense_integer_SSSA_ch,
  &gemm_34_chain,
  NULL, &gemm_34_layer, AI_STATIC, 
)
/**  Hybrid layers declarations section  *************************************/
void forward_lite_eltwise_integer_INT8_eltwise_9(_stai_network_context* net_ctx)
{
  conv2d_7_output_array.data = AI_PTR(net_ctx->_activations[0] + 2472);
  conv2d_7_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 2472);
  conv2d_8_output_array.data = AI_PTR(net_ctx->_activations[0] + 0);
  conv2d_8_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 0);
  eltwise_9_output_array.data = AI_PTR(net_ctx->_activations[0] + 2472);
  eltwise_9_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 2472);
  _STAI_NETWORK_EVENT_NODE_START_CB(9, 2, { conv2d_7_output.data->data,conv2d_8_output.data->data});
  forward_eltwise_integer_INT8(&eltwise_9_layer);
  _STAI_NETWORK_EVENT_NODE_STOP_CB(9, 1, { eltwise_9_output.data->data});
}
void forward_lite_eltwise_integer_INT8_eltwise_20(_stai_network_context* net_ctx)
{
  conv2d_18_output_array.data = AI_PTR(net_ctx->_activations[0] + 3504);
  conv2d_18_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 3504);
  conv2d_19_output_array.data = AI_PTR(net_ctx->_activations[0] + 1456);
  conv2d_19_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 1456);
  eltwise_20_output_array.data = AI_PTR(net_ctx->_activations[0] + 5104);
  eltwise_20_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 5104);
  _STAI_NETWORK_EVENT_NODE_START_CB(20, 2, { conv2d_18_output.data->data,conv2d_19_output.data->data});
  forward_eltwise_integer_INT8(&eltwise_20_layer);
  _STAI_NETWORK_EVENT_NODE_STOP_CB(20, 1, { eltwise_20_output.data->data});
}
void forward_lite_eltwise_integer_INT8_eltwise_31(_stai_network_context* net_ctx)
{
  conv2d_29_output_array.data = AI_PTR(net_ctx->_activations[0] + 3056);
  conv2d_29_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 3056);
  conv2d_30_output_array.data = AI_PTR(net_ctx->_activations[0] + 1184);
  conv2d_30_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 1184);
  eltwise_31_output_array.data = AI_PTR(net_ctx->_activations[0] + 4256);
  eltwise_31_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 4256);
  _STAI_NETWORK_EVENT_NODE_START_CB(31, 2, { conv2d_29_output.data->data,conv2d_30_output.data->data});
  forward_eltwise_integer_INT8(&eltwise_31_layer);
  _STAI_NETWORK_EVENT_NODE_STOP_CB(31, 1, { eltwise_31_output.data->data});
}
void forward_lite_ap_integer_INT8_pool_33(_stai_network_context* net_ctx)
{
  eltwise_31_output_array.data = AI_PTR(net_ctx->_activations[0] + 4256);
  eltwise_31_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 4256);
  pool_33_output_array.data = AI_PTR(net_ctx->_activations[0] + 0);
  pool_33_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 0);
  _STAI_NETWORK_EVENT_NODE_START_CB(33, 1, { eltwise_31_output0.data->data});
  forward_ap_integer_INT8(&pool_33_layer);
  _STAI_NETWORK_EVENT_NODE_STOP_CB(33, 1, { pool_33_output.data->data});
}
void forward_lite_dense_integer_SSSA_ch_gemm_34(_stai_network_context* net_ctx)
{
  pool_33_output_array.data = AI_PTR(net_ctx->_activations[0] + 0);
  pool_33_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 0);
  gemm_34_weights_array.data = AI_PTR(net_ctx->_weights[0] + 25696);
  gemm_34_weights_array.data_start = AI_PTR(net_ctx->_weights[0] + 25696);
  gemm_34_bias_array.data = AI_PTR(net_ctx->_weights[0] + 26272);
  gemm_34_bias_array.data_start = AI_PTR(net_ctx->_weights[0] + 26272);
  gemm_34_scratch0_array.data = AI_PTR(net_ctx->_activations[0] + 48);
  gemm_34_scratch0_array.data_start = AI_PTR(net_ctx->_activations[0] + 48);
  gemm_34_output_array.data = AI_PTR(net_ctx->_activations[0] + 192);
  gemm_34_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 192);
  _STAI_NETWORK_EVENT_NODE_START_CB(34, 1, { pool_33_output.data->data});
  forward_dense_integer_SSSA_ch(&gemm_34_layer);
  _STAI_NETWORK_EVENT_NODE_STOP_CB(34, 1, { gemm_34_output.data->data});
}

/*****************************************************************************/


static const ai_i8 conv2d_1_pad_before_v_pad_constant_value_const_s8[] = LITE_ARRAY_VALUES(-44);
static const ai_i16 conv2d_1_pad_before_t_in_0_fmt_bitsize_const_s16 = 8;
static const ai_u32 conv2d_1_pad_before_t_in_0_shape_h_const_u32 = 1;

static const ai_u16 conv2d_1_t_in_0_shape_w_const_u16 = 103;
static const ai_u16 conv2d_1_t_in_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_1_t_in_0_shape_ch_const_u16 = 40;
static const ai_u16 conv2d_1_t_out_0_shape_ch_const_u16 = 16;
static const ai_u16 conv2d_1_t_weight_0_shape_w_const_u16 = 3;
static const ai_u16 conv2d_1_t_weight_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_1_l_stride_1_const_u16 = 1;
static const ai_u16 conv2d_1_l_stride_0_const_u16 = 1;
static const ai_i8 conv2d_1_t_in_0_fmt_zero_const_s8 = -44;
static const ai_i8 conv2d_1_t_out_0_fmt_zero_const_s8 = -128;
static const ai_float conv2d_1_t_in_0_fmt_scale_const_f32 = 0.021429017186164856f;
static const ai_float conv2d_1_t_out_0_fmt_scale_const_f32 = 0.030223984271287918f;
static const ai_float conv2d_1_t_weight_0_fmt_scale_const_f32[] = LITE_ARRAY_VALUES(0.0017263427143916488f, 0.0020215322729200125f, 0.0013925740495324135f, 0.0021887251641601324f, 0.001407820382155478f, 0.0005301494966261089f, 0.0008273842395283282f, 0.0017702046316117048f, 0.0021507253404706717f, 0.001633750624023378f, 0.001262793317437172f, 0.0017231402453035116f, 0.0011826144764199853f, 0.00150899903383106f, 0.0014627451309934258f, 0.0019496895838528872f);
static const ai_layer_format_type conv2d_1_l_out_ch_format_const_layer_format_type = AI_LAYER_FORMAT_CHANNEL_LAST_VALID;
static const ai_u16 conv2d_1_t_out_0_shape_w_const_u16 = 101;
static const ai_u16 conv2d_1_t_out_0_shape_h_const_u16 = 1;

static const ai_i8 conv2d_4_pad_before_v_pad_constant_value_const_s8[] = LITE_ARRAY_VALUES(-128);
static const ai_i16 conv2d_4_pad_before_t_in_0_fmt_bitsize_const_s16 = 8;
static const ai_u32 conv2d_4_pad_before_t_in_0_shape_h_const_u32 = 1;

static const ai_u16 conv2d_4_t_in_0_shape_w_const_u16 = 103;
static const ai_u16 conv2d_4_t_in_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_4_t_in_0_shape_ch_const_u16 = 16;
static const ai_u16 conv2d_4_t_out_0_shape_ch_const_u16 = 24;
static const ai_u16 conv2d_4_t_weight_0_shape_w_const_u16 = 3;
static const ai_u16 conv2d_4_t_weight_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_4_l_stride_1_const_u16 = 1;
static const ai_u16 conv2d_4_l_stride_0_const_u16 = 1;
static const ai_i8 conv2d_4_t_in_0_fmt_zero_const_s8 = -128;
static const ai_i8 conv2d_4_t_out_0_fmt_zero_const_s8 = -128;
static const ai_float conv2d_4_t_in_0_fmt_scale_const_f32 = 0.030223984271287918f;
static const ai_float conv2d_4_t_out_0_fmt_scale_const_f32 = 0.03275705873966217f;
static const ai_float conv2d_4_t_weight_0_fmt_scale_const_f32[] = LITE_ARRAY_VALUES(0.004805067088454962f, 0.003284639911726117f, 0.005933596286922693f, 0.004163750912994146f, 0.006259753368794918f, 0.0047751921229064465f, 0.00800241343677044f, 0.0056277732364833355f, 0.008415314368903637f, 0.0065490021370351315f, 0.006852496415376663f, 0.002272192621603608f, 0.0057023982517421246f, 0.004331787116825581f, 0.004125733394175768f, 0.00248244171962142f, 0.0052716778591275215f, 0.004514699801802635f, 0.003185110632330179f, 0.0036211120896041393f, 0.002535270294174552f, 0.005743619054555893f, 0.005868882406502962f, 0.004125706385821104f);
static const ai_layer_format_type conv2d_4_l_out_ch_format_const_layer_format_type = AI_LAYER_FORMAT_CHANNEL_LAST_VALID;
static const ai_u16 conv2d_4_t_out_0_shape_w_const_u16 = 101;
static const ai_u16 conv2d_4_t_out_0_shape_h_const_u16 = 1;

static const ai_i8 conv2d_7_pad_before_v_pad_constant_value_const_s8[] = LITE_ARRAY_VALUES(-128);
static const ai_i16 conv2d_7_pad_before_t_in_0_fmt_bitsize_const_s16 = 8;
static const ai_u32 conv2d_7_pad_before_t_in_0_shape_h_const_u32 = 1;

static const ai_u16 conv2d_7_t_in_0_shape_w_const_u16 = 103;
static const ai_u16 conv2d_7_t_in_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_7_t_in_0_shape_ch_const_u16 = 24;
static const ai_u16 conv2d_7_t_out_0_shape_ch_const_u16 = 24;
static const ai_u16 conv2d_7_t_weight_0_shape_w_const_u16 = 3;
static const ai_u16 conv2d_7_t_weight_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_7_l_stride_1_const_u16 = 1;
static const ai_u16 conv2d_7_l_stride_0_const_u16 = 1;
static const ai_i8 conv2d_7_t_in_0_fmt_zero_const_s8 = -128;
static const ai_i8 conv2d_7_t_out_0_fmt_zero_const_s8 = -6;
static const ai_float conv2d_7_t_in_0_fmt_scale_const_f32 = 0.03275705873966217f;
static const ai_float conv2d_7_t_out_0_fmt_scale_const_f32 = 0.09187043458223343f;
static const ai_float conv2d_7_t_weight_0_fmt_scale_const_f32[] = LITE_ARRAY_VALUES(0.003226453671231866f, 0.003884512698277831f, 0.002461142372339964f, 0.006128817331045866f, 0.0033521102741360664f, 0.0029984889551997185f, 0.004371306858956814f, 0.003690642537549138f, 0.003711218945682049f, 0.002570073353126645f, 0.0020463229157030582f, 0.0027377568185329437f, 0.005496192257851362f, 0.0037012556567788124f, 0.0019801512826234102f, 0.003432578407227993f, 0.004464701749384403f, 0.003967811353504658f, 0.004426096566021442f, 0.005145777948200703f, 0.003568688640370965f, 0.0027392026968300343f, 0.0037634852342307568f, 0.002942623570561409f);
static const ai_layer_format_type conv2d_7_l_out_ch_format_const_layer_format_type = AI_LAYER_FORMAT_CHANNEL_LAST_VALID;
static const ai_u16 conv2d_7_t_out_0_shape_w_const_u16 = 101;
static const ai_u16 conv2d_7_t_out_0_shape_h_const_u16 = 1;

static const ai_u16 conv2d_8_t_in_0_shape_w_const_u16 = 101;
static const ai_u16 conv2d_8_t_in_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_8_l_stride_1_const_u16 = 1;
static const ai_u16 conv2d_8_l_stride_0_const_u16 = 1;
static const ai_u16 conv2d_8_t_in_0_shape_ch_const_u16 = 16;
static const ai_u16 conv2d_8_t_out_0_shape_ch_const_u16 = 24;
static const ai_i8 conv2d_8_t_in_0_fmt_zero_const_s8 = -128;
static const ai_i8 conv2d_8_t_out_0_fmt_zero_const_s8 = 5;
static const ai_float conv2d_8_t_in_0_fmt_scale_const_f32 = 0.030223984271287918f;
static const ai_float conv2d_8_t_out_0_fmt_scale_const_f32 = 0.05566877871751785f;
static const ai_float conv2d_8_t_weight_0_fmt_scale_const_f32[] = LITE_ARRAY_VALUES(0.0038196807727217674f, 0.00664233323186636f, 0.006137508433312178f, 0.003456920152530074f, 0.008101765997707844f, 0.006114154122769833f, 0.006490329280495644f, 0.00429580919444561f, 0.005756168160587549f, 0.011878570541739464f, 0.0036601079627871513f, 0.006206396967172623f, 0.004382945131510496f, 0.006779268849641085f, 0.008788094855844975f, 0.006296088453382254f, 0.0050640348345041275f, 0.009431739337742329f, 0.006648506503552198f, 0.004259259905666113f, 0.006149800959974527f, 0.00932680256664753f, 0.00921333022415638f, 0.005588088650256395f);
static const ai_layer_format_type conv2d_8_l_out_ch_format_const_layer_format_type = AI_LAYER_FORMAT_CHANNEL_LAST_VALID;


static const ai_u16 pool_12_t_in_0_shape_w_const_u16 = 101;
static const ai_u16 pool_12_t_in_0_shape_h_const_u16 = 1;
static const ai_u16 pool_12_t_in_0_shape_ch_const_u16 = 24;
static const ai_u16 pool_12_l_pool_size_1_const_u16 = 2;
static const ai_u16 pool_12_l_pool_size_0_const_u16 = 1;
static const ai_u16 pool_12_l_legacy_pool_pad_1_const_u16 = 0;
static const ai_u16 pool_12_l_legacy_pool_pad_0_const_u16 = 0;
static const ai_u16 pool_12_l_pool_stride_1_const_u16 = 2;
static const ai_u16 pool_12_l_pool_stride_0_const_u16 = 1;
static const ai_u16 pool_12_t_out_0_shape_w_const_u16 = 50;
static const ai_u16 pool_12_t_out_0_shape_h_const_u16 = 1;
static const ai_i8 pool_12_t_in_0_fmt_zero_const_s8 = -128;
static const ai_i8 pool_12_t_out_0_fmt_zero_const_s8 = -128;

static const ai_i8 conv2d_15_pad_before_v_pad_constant_value_const_s8[] = LITE_ARRAY_VALUES(-128);
static const ai_i16 conv2d_15_pad_before_t_in_0_fmt_bitsize_const_s16 = 8;
static const ai_u32 conv2d_15_pad_before_t_in_0_shape_h_const_u32 = 1;

static const ai_u16 conv2d_15_t_in_0_shape_w_const_u16 = 52;
static const ai_u16 conv2d_15_t_in_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_15_t_in_0_shape_ch_const_u16 = 24;
static const ai_u16 conv2d_15_t_out_0_shape_ch_const_u16 = 32;
static const ai_u16 conv2d_15_t_weight_0_shape_w_const_u16 = 3;
static const ai_u16 conv2d_15_t_weight_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_15_l_stride_1_const_u16 = 1;
static const ai_u16 conv2d_15_l_stride_0_const_u16 = 1;
static const ai_i8 conv2d_15_t_in_0_fmt_zero_const_s8 = -128;
static const ai_i8 conv2d_15_t_out_0_fmt_zero_const_s8 = -128;
static const ai_float conv2d_15_t_in_0_fmt_scale_const_f32 = 0.04797925055027008f;
static const ai_float conv2d_15_t_out_0_fmt_scale_const_f32 = 0.039165742695331573f;
static const ai_float conv2d_15_t_weight_0_fmt_scale_const_f32[] = LITE_ARRAY_VALUES(0.002275079255923629f, 0.002215875079855323f, 0.0028146477416157722f, 0.003908876329660416f, 0.003414678620174527f, 0.0035083554685115814f, 0.002793722553178668f, 0.0020567569881677628f, 0.0020372294820845127f, 0.0026490013115108013f, 0.003541931975632906f, 0.0025433977134525776f, 0.0034502455964684486f, 0.003393086139112711f, 0.0019915448501706123f, 0.0027386730071157217f, 0.0022671495098620653f, 0.0024382490664720535f, 0.00214195204898715f, 0.0019622487016022205f, 0.002909838454797864f, 0.0030808495357632637f, 0.0026481414679437876f, 0.0018035952234640718f, 0.0022471642587333918f, 0.0025444519706070423f, 0.0019522944930940866f, 0.0019774609245359898f, 0.002537837717682123f, 0.0022785402834415436f, 0.0026666675694286823f, 0.0027291537262499332f);
static const ai_layer_format_type conv2d_15_l_out_ch_format_const_layer_format_type = AI_LAYER_FORMAT_CHANNEL_LAST_VALID;
static const ai_u16 conv2d_15_t_out_0_shape_w_const_u16 = 50;
static const ai_u16 conv2d_15_t_out_0_shape_h_const_u16 = 1;

static const ai_i8 conv2d_18_pad_before_v_pad_constant_value_const_s8[] = LITE_ARRAY_VALUES(-128);
static const ai_i16 conv2d_18_pad_before_t_in_0_fmt_bitsize_const_s16 = 8;
static const ai_u32 conv2d_18_pad_before_t_in_0_shape_h_const_u32 = 1;

static const ai_u16 conv2d_18_t_in_0_shape_w_const_u16 = 52;
static const ai_u16 conv2d_18_t_in_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_18_t_in_0_shape_ch_const_u16 = 32;
static const ai_u16 conv2d_18_t_out_0_shape_ch_const_u16 = 32;
static const ai_u16 conv2d_18_t_weight_0_shape_w_const_u16 = 3;
static const ai_u16 conv2d_18_t_weight_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_18_l_stride_1_const_u16 = 1;
static const ai_u16 conv2d_18_l_stride_0_const_u16 = 1;
static const ai_i8 conv2d_18_t_in_0_fmt_zero_const_s8 = -128;
static const ai_i8 conv2d_18_t_out_0_fmt_zero_const_s8 = 1;
static const ai_float conv2d_18_t_in_0_fmt_scale_const_f32 = 0.039165742695331573f;
static const ai_float conv2d_18_t_out_0_fmt_scale_const_f32 = 0.08428774029016495f;
static const ai_float conv2d_18_t_weight_0_fmt_scale_const_f32[] = LITE_ARRAY_VALUES(0.005049733445048332f, 0.004624923225492239f, 0.003990734461694956f, 0.003081726608797908f, 0.005334553308784962f, 0.0034347320906817913f, 0.0048257093876600266f, 0.002623914508149028f, 0.004401828162372112f, 0.003874576883390546f, 0.004085134714841843f, 0.004728957079350948f, 0.0042495448142290115f, 0.005970465950667858f, 0.003529903944581747f, 0.003441441571339965f, 0.00423775939270854f, 0.005400878842920065f, 0.004442956764250994f, 0.0032635845709592104f, 0.004155823029577732f, 0.004484614357352257f, 0.004171050153672695f, 0.0035889644641429186f, 0.0036089038476347923f, 0.004212864208966494f, 0.003609125269576907f, 0.004231473430991173f, 0.003123462200164795f, 0.004913609474897385f, 0.003965040203183889f, 0.00472516193985939f);
static const ai_layer_format_type conv2d_18_l_out_ch_format_const_layer_format_type = AI_LAYER_FORMAT_CHANNEL_LAST_VALID;
static const ai_u16 conv2d_18_t_out_0_shape_w_const_u16 = 50;
static const ai_u16 conv2d_18_t_out_0_shape_h_const_u16 = 1;

static const ai_u16 conv2d_19_t_in_0_shape_w_const_u16 = 50;
static const ai_u16 conv2d_19_t_in_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_19_l_stride_1_const_u16 = 1;
static const ai_u16 conv2d_19_l_stride_0_const_u16 = 1;
static const ai_u16 conv2d_19_t_in_0_shape_ch_const_u16 = 24;
static const ai_u16 conv2d_19_t_out_0_shape_ch_const_u16 = 32;
static const ai_i8 conv2d_19_t_in_0_fmt_zero_const_s8 = -128;
static const ai_i8 conv2d_19_t_out_0_fmt_zero_const_s8 = 11;
static const ai_float conv2d_19_t_in_0_fmt_scale_const_f32 = 0.04797925055027008f;
static const ai_float conv2d_19_t_out_0_fmt_scale_const_f32 = 0.06355226039886475f;
static const ai_float conv2d_19_t_weight_0_fmt_scale_const_f32[] = LITE_ARRAY_VALUES(0.0022883277852088213f, 0.0022359483409672976f, 0.0030963460449129343f, 0.002387130632996559f, 0.003370623104274273f, 0.0026541126426309347f, 0.002584123518317938f, 0.002695369301363826f, 0.002231856808066368f, 0.002178565366193652f, 0.002458899049088359f, 0.00234996248036623f, 0.003339025191962719f, 0.002040520776063204f, 0.0036400840617716312f, 0.002589499345049262f, 0.002519056899473071f, 0.0021149066742509604f, 0.0018837532261386514f, 0.0023499622475355864f, 0.0024449520278722048f, 0.001727374386973679f, 0.0031464481726288795f, 0.0034234803169965744f, 0.0023022310342639685f, 0.003046372439712286f, 0.004198212176561356f, 0.0027505403850227594f, 0.0020030979067087173f, 0.0023678806610405445f, 0.0030271776486188173f, 0.003949172329157591f);
static const ai_layer_format_type conv2d_19_l_out_ch_format_const_layer_format_type = AI_LAYER_FORMAT_CHANNEL_LAST_VALID;


static const ai_u16 pool_23_t_in_0_shape_w_const_u16 = 50;
static const ai_u16 pool_23_t_in_0_shape_h_const_u16 = 1;
static const ai_u16 pool_23_t_in_0_shape_ch_const_u16 = 32;
static const ai_u16 pool_23_l_pool_size_1_const_u16 = 2;
static const ai_u16 pool_23_l_pool_size_0_const_u16 = 1;
static const ai_u16 pool_23_l_legacy_pool_pad_1_const_u16 = 0;
static const ai_u16 pool_23_l_legacy_pool_pad_0_const_u16 = 0;
static const ai_u16 pool_23_l_pool_stride_1_const_u16 = 2;
static const ai_u16 pool_23_l_pool_stride_0_const_u16 = 1;
static const ai_u16 pool_23_t_out_0_shape_w_const_u16 = 25;
static const ai_u16 pool_23_t_out_0_shape_h_const_u16 = 1;
static const ai_i8 pool_23_t_in_0_fmt_zero_const_s8 = -128;
static const ai_i8 pool_23_t_out_0_fmt_zero_const_s8 = -128;

static const ai_i8 conv2d_26_pad_before_v_pad_constant_value_const_s8[] = LITE_ARRAY_VALUES(-128);
static const ai_i16 conv2d_26_pad_before_t_in_0_fmt_bitsize_const_s16 = 8;
static const ai_u32 conv2d_26_pad_before_t_in_0_shape_h_const_u32 = 1;

static const ai_u16 conv2d_26_t_in_0_shape_w_const_u16 = 27;
static const ai_u16 conv2d_26_t_in_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_26_t_in_0_shape_ch_const_u16 = 32;
static const ai_u16 conv2d_26_t_out_0_shape_ch_const_u16 = 48;
static const ai_u16 conv2d_26_t_weight_0_shape_w_const_u16 = 3;
static const ai_u16 conv2d_26_t_weight_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_26_l_stride_1_const_u16 = 1;
static const ai_u16 conv2d_26_l_stride_0_const_u16 = 1;
static const ai_i8 conv2d_26_t_in_0_fmt_zero_const_s8 = -128;
static const ai_i8 conv2d_26_t_out_0_fmt_zero_const_s8 = -128;
static const ai_float conv2d_26_t_in_0_fmt_scale_const_f32 = 0.03821671009063721f;
static const ai_float conv2d_26_t_out_0_fmt_scale_const_f32 = 0.029705621302127838f;
static const ai_float conv2d_26_t_weight_0_fmt_scale_const_f32[] = LITE_ARRAY_VALUES(0.0021297845523804426f, 0.0022151446901261806f, 0.0022573424503207207f, 0.0024720386136323214f, 0.00346402358263731f, 0.0029093543998897076f, 0.0017338470788672566f, 0.003508985508233309f, 0.0020482332911342382f, 0.0031961610075086355f, 0.001748303067870438f, 0.0022942812647670507f, 0.002870851429179311f, 0.0026007676497101784f, 0.0029253039974719286f, 0.0022053855936974287f, 0.002968672662973404f, 0.0030242896173149347f, 0.0031222994439303875f, 0.0030708673875778913f, 0.0021007054019719362f, 0.002392298774793744f, 0.0024287388660013676f, 0.0027779110241681337f, 0.002240848960354924f, 0.003008793340995908f, 0.0024172214325517416f, 0.0023290785029530525f, 0.002696271287277341f, 0.0031780421268194914f, 0.00217621773481369f, 0.003153605852276087f, 0.0024400404654443264f, 0.0023527508601546288f, 0.00175910082180053f, 0.0019016109872609377f, 0.002832956612110138f, 0.0024545693304389715f, 0.0033115854021161795f, 0.002752758329734206f, 0.002281274413689971f, 0.0023675442207604647f, 0.0023829839192330837f, 0.002939984668046236f, 0.002527884440496564f, 0.0023227971978485584f, 0.003091610735282302f, 0.0031286675948649645f);
static const ai_layer_format_type conv2d_26_l_out_ch_format_const_layer_format_type = AI_LAYER_FORMAT_CHANNEL_LAST_VALID;
static const ai_u16 conv2d_26_t_out_0_shape_w_const_u16 = 25;
static const ai_u16 conv2d_26_t_out_0_shape_h_const_u16 = 1;

static const ai_i8 conv2d_29_pad_before_v_pad_constant_value_const_s8[] = LITE_ARRAY_VALUES(-128);
static const ai_i16 conv2d_29_pad_before_t_in_0_fmt_bitsize_const_s16 = 8;
static const ai_u32 conv2d_29_pad_before_t_in_0_shape_h_const_u32 = 1;

static const ai_u16 conv2d_29_t_in_0_shape_w_const_u16 = 27;
static const ai_u16 conv2d_29_t_in_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_29_t_in_0_shape_ch_const_u16 = 48;
static const ai_u16 conv2d_29_t_out_0_shape_ch_const_u16 = 48;
static const ai_u16 conv2d_29_t_weight_0_shape_w_const_u16 = 3;
static const ai_u16 conv2d_29_t_weight_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_29_l_stride_1_const_u16 = 1;
static const ai_u16 conv2d_29_l_stride_0_const_u16 = 1;
static const ai_i8 conv2d_29_t_in_0_fmt_zero_const_s8 = -128;
static const ai_i8 conv2d_29_t_out_0_fmt_zero_const_s8 = -30;
static const ai_float conv2d_29_t_in_0_fmt_scale_const_f32 = 0.029705621302127838f;
static const ai_float conv2d_29_t_out_0_fmt_scale_const_f32 = 0.1945708990097046f;
static const ai_float conv2d_29_t_weight_0_fmt_scale_const_f32[] = LITE_ARRAY_VALUES(0.012075208127498627f, 0.015683112666010857f, 0.011749708093702793f, 0.010700969956815243f, 0.01471858099102974f, 0.011963949538767338f, 0.010461699217557907f, 0.012460615485906601f, 0.010058116167783737f, 0.010799756273627281f, 0.012940444983541965f, 0.010756099596619606f, 0.015973664820194244f, 0.011513925157487392f, 0.012583324685692787f, 0.014548955485224724f, 0.009799742139875889f, 0.01193239912390709f, 0.011152585037052631f, 0.010187449865043163f, 0.013256729580461979f, 0.011859213002026081f, 0.012228000909090042f, 0.014280729927122593f, 0.009932954795658588f, 0.012247874401509762f, 0.011850577779114246f, 0.01258199755102396f, 0.01004159078001976f, 0.00922338105738163f, 0.01374463364481926f, 0.014702731743454933f, 0.01169887837022543f, 0.010688899084925652f, 0.011734780855476856f, 0.0130629763007164f, 0.013134527951478958f, 0.012643500231206417f, 0.014050505124032497f, 0.013458088971674442f, 0.011308934539556503f, 0.013106727972626686f, 0.012395670637488365f, 0.01524744089692831f, 0.009155252948403358f, 0.011034187860786915f, 0.013715038076043129f, 0.01460434403270483f);
static const ai_layer_format_type conv2d_29_l_out_ch_format_const_layer_format_type = AI_LAYER_FORMAT_CHANNEL_LAST_VALID;
static const ai_u16 conv2d_29_t_out_0_shape_w_const_u16 = 25;
static const ai_u16 conv2d_29_t_out_0_shape_h_const_u16 = 1;

static const ai_u16 conv2d_30_t_in_0_shape_w_const_u16 = 25;
static const ai_u16 conv2d_30_t_in_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_30_l_stride_1_const_u16 = 1;
static const ai_u16 conv2d_30_l_stride_0_const_u16 = 1;
static const ai_u16 conv2d_30_t_in_0_shape_ch_const_u16 = 32;
static const ai_u16 conv2d_30_t_out_0_shape_ch_const_u16 = 48;
static const ai_i8 conv2d_30_t_in_0_fmt_zero_const_s8 = -128;
static const ai_i8 conv2d_30_t_out_0_fmt_zero_const_s8 = -23;
static const ai_float conv2d_30_t_in_0_fmt_scale_const_f32 = 0.03821671009063721f;
static const ai_float conv2d_30_t_out_0_fmt_scale_const_f32 = 0.08382745087146759f;
static const ai_float conv2d_30_t_weight_0_fmt_scale_const_f32[] = LITE_ARRAY_VALUES(0.004540944006294012f, 0.004051788244396448f, 0.002863457892090082f, 0.006487554404884577f, 0.0039893630892038345f, 0.004170262720435858f, 0.0060954331420362f, 0.0034377186093479395f, 0.0038805725052952766f, 0.006667078007012606f, 0.004230310209095478f, 0.002826459938660264f, 0.006692673545330763f, 0.005536082666367292f, 0.0030543794855475426f, 0.004178306087851524f, 0.005485136993229389f, 0.0056780856102705f, 0.005174768157303333f, 0.004517112858593464f, 0.004435178358107805f, 0.003952761646360159f, 0.005467930808663368f, 0.005584719590842724f, 0.004723941441625357f, 0.0054755182936787605f, 0.004370982758700848f, 0.004706844221800566f, 0.004432511515915394f, 0.004518491681665182f, 0.0037130184937268496f, 0.003909698687493801f, 0.005848404951393604f, 0.003939746879041195f, 0.003364674746990204f, 0.004198872018605471f, 0.003390686819329858f, 0.0038771703839302063f, 0.004826899152249098f, 0.0050691235810518265f, 0.004771325271576643f, 0.00598923722282052f, 0.004834049381315708f, 0.003365346696227789f, 0.004808966536074877f, 0.00606538588181138f, 0.004200577270239592f, 0.005728830583393574f);
static const ai_layer_format_type conv2d_30_l_out_ch_format_const_layer_format_type = AI_LAYER_FORMAT_CHANNEL_LAST_VALID;




static const ai_u32 nl_35_t_in_0_shape_ch_prod_const_u32 = 12;
STAI_API_ENTRY
stai_return_code stai_network_run(
  stai_network* network,
  const stai_run_mode mode)
{
   STAI_UNUSED(mode)
  _STAI_CONTEXT_ACQUIRE(net_ctx, network)

  _STAI_SET_ERROR(net_ctx, (net_ctx->_flags & STAI_FLAG_ACTIVATIONS) != STAI_FLAG_ACTIVATIONS,
        STAI_ERROR_NETWORK_INVALID_ACTIVATIONS_PTR, net_ctx->_return_code)

  _STAI_SET_ERROR(net_ctx, (net_ctx->_flags & STAI_FLAG_INPUTS) != STAI_FLAG_INPUTS,
                  STAI_ERROR_NETWORK_INVALID_IN_PTR, net_ctx->_return_code)
  _STAI_SET_ERROR(net_ctx, (net_ctx->_flags & STAI_FLAG_OUTPUTS) != STAI_FLAG_OUTPUTS,
                  STAI_ERROR_NETWORK_INVALID_OUT_PTR, net_ctx->_return_code)

  _STAI_SET_ERROR(net_ctx, (net_ctx->_flags & STAI_FLAG_WEIGHTS) != STAI_FLAG_WEIGHTS,
                  STAI_ERROR_NETWORK_INVALID_WEIGHTS_PTR, net_ctx->_return_code)


  /* LITE_KERNEL_SECTION BEGIN conv2d_1_pad_before */
  {
      const ai_ptr conv2d_1_pad_before_t_in_0_ptr_const_ptr = (ai_ptr)(net_ctx->_inputs[0] + 0);
    ai_ptr conv2d_1_pad_before_t_out_0_ptr_ptr = (ai_ptr)(net_ctx->_activations[0] + 776);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(1, 1, {(stai_ptr) conv2d_1_pad_before_t_in_0_ptr_const_ptr});
    
  forward_lite_pad_constant(conv2d_1_pad_before_t_in_0_ptr_const_ptr, conv2d_1_pad_before_t_out_0_ptr_ptr, (ai_handle)(conv2d_1_pad_before_v_pad_constant_value_const_s8), conv2d_1_pad_before_t_in_0_fmt_bitsize_const_s16, conv2d_1_pad_before_t_in_0_shape_h_const_u32, (ai_i32)(1), (ai_i32)(4040), (ai_i32)(0), (ai_i32)(0), (ai_i32)(40), (ai_i32)(40));
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(1, 1, {(stai_ptr) conv2d_1_pad_before_t_out_0_ptr_ptr});
  }
  /* LITE_KERNEL_SECTION END conv2d_1_pad_before */
  /* LITE_KERNEL_SECTION BEGIN conv2d_1 */
  {
      const ai_i8* conv2d_1_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 776);
    const ai_i8* conv2d_1_t_weight_0_ptr_const_s8 = (ai_i8*)(net_ctx->_weights[0] + 0);
    const ai_i32* conv2d_1_t_weight_1_ptr_const_s32 = (ai_i32*)(net_ctx->_weights[0] + 1920);
    ai_i8* conv2d_1_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_activations[0] + 4896);
    ai_i16* conv2d_1_t_scratch_0_ptr_s16 = (ai_i16*)(net_ctx->_activations[0] + 136);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(1, 1, {(stai_ptr) conv2d_1_t_in_0_ptr_const_s8});
    
  forward_lite_conv2d_deep_sssa8_ch(conv2d_1_t_in_0_ptr_const_s8, conv2d_1_t_in_0_shape_w_const_u16, conv2d_1_t_in_0_shape_h_const_u16, conv2d_1_t_in_0_shape_ch_const_u16, conv2d_1_t_weight_0_ptr_const_s8, conv2d_1_t_out_0_shape_ch_const_u16, conv2d_1_t_weight_0_shape_w_const_u16, conv2d_1_t_weight_0_shape_h_const_u16, conv2d_1_l_stride_1_const_u16, conv2d_1_l_stride_0_const_u16, conv2d_1_t_weight_1_ptr_const_s32, conv2d_1_t_in_0_fmt_zero_const_s8, conv2d_1_t_out_0_fmt_zero_const_s8, conv2d_1_t_in_0_fmt_scale_const_f32, conv2d_1_t_out_0_fmt_scale_const_f32, conv2d_1_t_weight_0_fmt_scale_const_f32, conv2d_1_l_out_ch_format_const_layer_format_type, conv2d_1_t_out_0_ptr_s8, conv2d_1_t_out_0_shape_w_const_u16, conv2d_1_t_out_0_shape_h_const_u16, 1, 1, 640, conv2d_1_t_scratch_0_ptr_s16);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(1, 1, {(stai_ptr) conv2d_1_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END conv2d_1 */
  /* LITE_KERNEL_SECTION BEGIN conv2d_4_pad_before */
  {
      const ai_ptr conv2d_4_pad_before_t_in_0_ptr_const_ptr = (ai_ptr)(net_ctx->_activations[0] + 4896);
    ai_ptr conv2d_4_pad_before_t_out_0_ptr_ptr = (ai_ptr)(net_ctx->_activations[0] + 136);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(4, 1, {(stai_ptr) conv2d_4_pad_before_t_in_0_ptr_const_ptr});
    
  forward_lite_pad_constant(conv2d_4_pad_before_t_in_0_ptr_const_ptr, conv2d_4_pad_before_t_out_0_ptr_ptr, (ai_handle)(conv2d_4_pad_before_v_pad_constant_value_const_s8), conv2d_4_pad_before_t_in_0_fmt_bitsize_const_s16, conv2d_4_pad_before_t_in_0_shape_h_const_u32, (ai_i32)(1), (ai_i32)(1616), (ai_i32)(0), (ai_i32)(0), (ai_i32)(16), (ai_i32)(16));
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(4, 1, {(stai_ptr) conv2d_4_pad_before_t_out_0_ptr_ptr});
  }
  /* LITE_KERNEL_SECTION END conv2d_4_pad_before */
  /* LITE_KERNEL_SECTION BEGIN conv2d_4 */
  {
      const ai_i8* conv2d_4_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 136);
    const ai_i8* conv2d_4_t_weight_0_ptr_const_s8 = (ai_i8*)(net_ctx->_weights[0] + 1984);
    const ai_i32* conv2d_4_t_weight_1_ptr_const_s32 = (ai_i32*)(net_ctx->_weights[0] + 3136);
    ai_i8* conv2d_4_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_activations[0] + 2472);
    ai_i16* conv2d_4_t_scratch_0_ptr_s16 = (ai_i16*)(net_ctx->_activations[0] + 1784);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(4, 1, {(stai_ptr) conv2d_4_t_in_0_ptr_const_s8});
    
  forward_lite_conv2d_deep_sssa8_ch(conv2d_4_t_in_0_ptr_const_s8, conv2d_4_t_in_0_shape_w_const_u16, conv2d_4_t_in_0_shape_h_const_u16, conv2d_4_t_in_0_shape_ch_const_u16, conv2d_4_t_weight_0_ptr_const_s8, conv2d_4_t_out_0_shape_ch_const_u16, conv2d_4_t_weight_0_shape_w_const_u16, conv2d_4_t_weight_0_shape_h_const_u16, conv2d_4_l_stride_1_const_u16, conv2d_4_l_stride_0_const_u16, conv2d_4_t_weight_1_ptr_const_s32, conv2d_4_t_in_0_fmt_zero_const_s8, conv2d_4_t_out_0_fmt_zero_const_s8, conv2d_4_t_in_0_fmt_scale_const_f32, conv2d_4_t_out_0_fmt_scale_const_f32, conv2d_4_t_weight_0_fmt_scale_const_f32, conv2d_4_l_out_ch_format_const_layer_format_type, conv2d_4_t_out_0_ptr_s8, conv2d_4_t_out_0_shape_w_const_u16, conv2d_4_t_out_0_shape_h_const_u16, 1, 1, 384, conv2d_4_t_scratch_0_ptr_s16);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(4, 1, {(stai_ptr) conv2d_4_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END conv2d_4 */
  /* LITE_KERNEL_SECTION BEGIN conv2d_7_pad_before */
  {
      const ai_ptr conv2d_7_pad_before_t_in_0_ptr_const_ptr = (ai_ptr)(net_ctx->_activations[0] + 2472);
    ai_ptr conv2d_7_pad_before_t_out_0_ptr_ptr = (ai_ptr)(net_ctx->_activations[0] + 0);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(7, 1, {(stai_ptr) conv2d_7_pad_before_t_in_0_ptr_const_ptr});
    
  forward_lite_pad_constant(conv2d_7_pad_before_t_in_0_ptr_const_ptr, conv2d_7_pad_before_t_out_0_ptr_ptr, (ai_handle)(conv2d_7_pad_before_v_pad_constant_value_const_s8), conv2d_7_pad_before_t_in_0_fmt_bitsize_const_s16, conv2d_7_pad_before_t_in_0_shape_h_const_u32, (ai_i32)(1), (ai_i32)(2424), (ai_i32)(0), (ai_i32)(0), (ai_i32)(24), (ai_i32)(24));
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(7, 1, {(stai_ptr) conv2d_7_pad_before_t_out_0_ptr_ptr});
  }
  /* LITE_KERNEL_SECTION END conv2d_7_pad_before */
  /* LITE_KERNEL_SECTION BEGIN conv2d_7 */
  {
      const ai_i8* conv2d_7_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 0);
    const ai_i8* conv2d_7_t_weight_0_ptr_const_s8 = (ai_i8*)(net_ctx->_weights[0] + 3232);
    const ai_i32* conv2d_7_t_weight_1_ptr_const_s32 = (ai_i32*)(net_ctx->_weights[0] + 4960);
    ai_i8* conv2d_7_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_activations[0] + 2472);
    ai_i16* conv2d_7_t_scratch_0_ptr_s16 = (ai_i16*)(net_ctx->_activations[0] + 6512);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(7, 1, {(stai_ptr) conv2d_7_t_in_0_ptr_const_s8});
    
  forward_lite_conv2d_deep_sssa8_ch(conv2d_7_t_in_0_ptr_const_s8, conv2d_7_t_in_0_shape_w_const_u16, conv2d_7_t_in_0_shape_h_const_u16, conv2d_7_t_in_0_shape_ch_const_u16, conv2d_7_t_weight_0_ptr_const_s8, conv2d_7_t_out_0_shape_ch_const_u16, conv2d_7_t_weight_0_shape_w_const_u16, conv2d_7_t_weight_0_shape_h_const_u16, conv2d_7_l_stride_1_const_u16, conv2d_7_l_stride_0_const_u16, conv2d_7_t_weight_1_ptr_const_s32, conv2d_7_t_in_0_fmt_zero_const_s8, conv2d_7_t_out_0_fmt_zero_const_s8, conv2d_7_t_in_0_fmt_scale_const_f32, conv2d_7_t_out_0_fmt_scale_const_f32, conv2d_7_t_weight_0_fmt_scale_const_f32, conv2d_7_l_out_ch_format_const_layer_format_type, conv2d_7_t_out_0_ptr_s8, conv2d_7_t_out_0_shape_w_const_u16, conv2d_7_t_out_0_shape_h_const_u16, 1, 1, 512, conv2d_7_t_scratch_0_ptr_s16);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(7, 1, {(stai_ptr) conv2d_7_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END conv2d_7 */
  /* LITE_KERNEL_SECTION BEGIN conv2d_8 */
  {
      const ai_i8* conv2d_8_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 4896);
    const ai_i8* conv2d_8_t_weight_0_ptr_const_s8 = (ai_i8*)(net_ctx->_weights[0] + 5056);
    const ai_i32* conv2d_8_t_weight_1_ptr_const_s32 = (ai_i32*)(net_ctx->_weights[0] + 5440);
    ai_i8* conv2d_8_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_activations[0] + 0);
    ai_i16* conv2d_8_t_scratch_0_ptr_s16 = (ai_i16*)(net_ctx->_activations[0] + 6512);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(8, 1, {(stai_ptr) conv2d_8_t_in_0_ptr_const_s8});
    
  forward_lite_pw_sssa8_ch(conv2d_8_t_in_0_ptr_const_s8, conv2d_8_t_in_0_shape_w_const_u16, conv2d_8_t_in_0_shape_h_const_u16, conv2d_8_l_stride_1_const_u16, conv2d_8_l_stride_0_const_u16, conv2d_8_t_in_0_shape_ch_const_u16, conv2d_8_t_weight_0_ptr_const_s8, conv2d_8_t_out_0_shape_ch_const_u16, conv2d_8_t_weight_1_ptr_const_s32, conv2d_8_t_in_0_fmt_zero_const_s8, conv2d_8_t_out_0_fmt_zero_const_s8, conv2d_8_t_in_0_fmt_scale_const_f32, conv2d_8_t_out_0_fmt_scale_const_f32, conv2d_8_t_weight_0_fmt_scale_const_f32, conv2d_8_l_out_ch_format_const_layer_format_type, conv2d_8_t_out_0_ptr_s8, 1, 192, conv2d_8_t_scratch_0_ptr_s16);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(8, 1, {(stai_ptr) conv2d_8_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END conv2d_8 */
  /* LITE_KERNEL_SECTION BEGIN eltwise_9 */
  {
    
  forward_lite_eltwise_integer_INT8_eltwise_9(net_ctx);
  }
  /* LITE_KERNEL_SECTION END eltwise_9 */
  /* LITE_KERNEL_SECTION BEGIN pool_12 */
  {
      const ai_i8* pool_12_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 2472);
    ai_i8* pool_12_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_activations[0] + 0);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(12, 1, {(stai_ptr) pool_12_t_in_0_ptr_const_s8});
    
  forward_lite_maxpool_is8os8_scalepos(pool_12_t_in_0_ptr_const_s8, pool_12_t_out_0_ptr_s8, pool_12_t_in_0_shape_w_const_u16, pool_12_t_in_0_shape_h_const_u16, pool_12_t_in_0_shape_ch_const_u16, pool_12_l_pool_size_1_const_u16, pool_12_l_pool_size_0_const_u16, pool_12_l_legacy_pool_pad_1_const_u16, pool_12_l_legacy_pool_pad_0_const_u16, pool_12_l_pool_stride_1_const_u16, pool_12_l_pool_stride_0_const_u16, pool_12_t_out_0_shape_w_const_u16, pool_12_t_out_0_shape_h_const_u16, 1.0f, pool_12_t_in_0_fmt_zero_const_s8, pool_12_t_out_0_fmt_zero_const_s8);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(12, 1, {(stai_ptr) pool_12_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END pool_12 */
  /* LITE_KERNEL_SECTION BEGIN conv2d_15_pad_before */
  {
      const ai_ptr conv2d_15_pad_before_t_in_0_ptr_const_ptr = (ai_ptr)(net_ctx->_activations[0] + 0);
    ai_ptr conv2d_15_pad_before_t_out_0_ptr_ptr = (ai_ptr)(net_ctx->_activations[0] + 1200);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(15, 1, {(stai_ptr) conv2d_15_pad_before_t_in_0_ptr_const_ptr});
    
  forward_lite_pad_constant(conv2d_15_pad_before_t_in_0_ptr_const_ptr, conv2d_15_pad_before_t_out_0_ptr_ptr, (ai_handle)(conv2d_15_pad_before_v_pad_constant_value_const_s8), conv2d_15_pad_before_t_in_0_fmt_bitsize_const_s16, conv2d_15_pad_before_t_in_0_shape_h_const_u32, (ai_i32)(1), (ai_i32)(1200), (ai_i32)(0), (ai_i32)(0), (ai_i32)(24), (ai_i32)(24));
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(15, 1, {(stai_ptr) conv2d_15_pad_before_t_out_0_ptr_ptr});
  }
  /* LITE_KERNEL_SECTION END conv2d_15_pad_before */
  /* LITE_KERNEL_SECTION BEGIN conv2d_15 */
  {
      const ai_i8* conv2d_15_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 1200);
    const ai_i8* conv2d_15_t_weight_0_ptr_const_s8 = (ai_i8*)(net_ctx->_weights[0] + 5536);
    const ai_i32* conv2d_15_t_weight_1_ptr_const_s32 = (ai_i32*)(net_ctx->_weights[0] + 7840);
    ai_i8* conv2d_15_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_activations[0] + 3024);
    ai_i16* conv2d_15_t_scratch_0_ptr_s16 = (ai_i16*)(net_ctx->_activations[0] + 2448);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(15, 1, {(stai_ptr) conv2d_15_t_in_0_ptr_const_s8});
    
  forward_lite_conv2d_deep_sssa8_ch(conv2d_15_t_in_0_ptr_const_s8, conv2d_15_t_in_0_shape_w_const_u16, conv2d_15_t_in_0_shape_h_const_u16, conv2d_15_t_in_0_shape_ch_const_u16, conv2d_15_t_weight_0_ptr_const_s8, conv2d_15_t_out_0_shape_ch_const_u16, conv2d_15_t_weight_0_shape_w_const_u16, conv2d_15_t_weight_0_shape_h_const_u16, conv2d_15_l_stride_1_const_u16, conv2d_15_l_stride_0_const_u16, conv2d_15_t_weight_1_ptr_const_s32, conv2d_15_t_in_0_fmt_zero_const_s8, conv2d_15_t_out_0_fmt_zero_const_s8, conv2d_15_t_in_0_fmt_scale_const_f32, conv2d_15_t_out_0_fmt_scale_const_f32, conv2d_15_t_weight_0_fmt_scale_const_f32, conv2d_15_l_out_ch_format_const_layer_format_type, conv2d_15_t_out_0_ptr_s8, conv2d_15_t_out_0_shape_w_const_u16, conv2d_15_t_out_0_shape_h_const_u16, 1, 1, 576, conv2d_15_t_scratch_0_ptr_s16);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(15, 1, {(stai_ptr) conv2d_15_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END conv2d_15 */
  /* LITE_KERNEL_SECTION BEGIN conv2d_18_pad_before */
  {
      const ai_ptr conv2d_18_pad_before_t_in_0_ptr_const_ptr = (ai_ptr)(net_ctx->_activations[0] + 3024);
    ai_ptr conv2d_18_pad_before_t_out_0_ptr_ptr = (ai_ptr)(net_ctx->_activations[0] + 1200);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(18, 1, {(stai_ptr) conv2d_18_pad_before_t_in_0_ptr_const_ptr});
    
  forward_lite_pad_constant(conv2d_18_pad_before_t_in_0_ptr_const_ptr, conv2d_18_pad_before_t_out_0_ptr_ptr, (ai_handle)(conv2d_18_pad_before_v_pad_constant_value_const_s8), conv2d_18_pad_before_t_in_0_fmt_bitsize_const_s16, conv2d_18_pad_before_t_in_0_shape_h_const_u32, (ai_i32)(1), (ai_i32)(1600), (ai_i32)(0), (ai_i32)(0), (ai_i32)(32), (ai_i32)(32));
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(18, 1, {(stai_ptr) conv2d_18_pad_before_t_out_0_ptr_ptr});
  }
  /* LITE_KERNEL_SECTION END conv2d_18_pad_before */
  /* LITE_KERNEL_SECTION BEGIN conv2d_18 */
  {
      const ai_i8* conv2d_18_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 1200);
    const ai_i8* conv2d_18_t_weight_0_ptr_const_s8 = (ai_i8*)(net_ctx->_weights[0] + 7968);
    const ai_i32* conv2d_18_t_weight_1_ptr_const_s32 = (ai_i32*)(net_ctx->_weights[0] + 11040);
    ai_i8* conv2d_18_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_activations[0] + 3504);
    ai_i16* conv2d_18_t_scratch_0_ptr_s16 = (ai_i16*)(net_ctx->_activations[0] + 2864);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(18, 1, {(stai_ptr) conv2d_18_t_in_0_ptr_const_s8});
    
  forward_lite_conv2d_deep_sssa8_ch(conv2d_18_t_in_0_ptr_const_s8, conv2d_18_t_in_0_shape_w_const_u16, conv2d_18_t_in_0_shape_h_const_u16, conv2d_18_t_in_0_shape_ch_const_u16, conv2d_18_t_weight_0_ptr_const_s8, conv2d_18_t_out_0_shape_ch_const_u16, conv2d_18_t_weight_0_shape_w_const_u16, conv2d_18_t_weight_0_shape_h_const_u16, conv2d_18_l_stride_1_const_u16, conv2d_18_l_stride_0_const_u16, conv2d_18_t_weight_1_ptr_const_s32, conv2d_18_t_in_0_fmt_zero_const_s8, conv2d_18_t_out_0_fmt_zero_const_s8, conv2d_18_t_in_0_fmt_scale_const_f32, conv2d_18_t_out_0_fmt_scale_const_f32, conv2d_18_t_weight_0_fmt_scale_const_f32, conv2d_18_l_out_ch_format_const_layer_format_type, conv2d_18_t_out_0_ptr_s8, conv2d_18_t_out_0_shape_w_const_u16, conv2d_18_t_out_0_shape_h_const_u16, 1, 1, 640, conv2d_18_t_scratch_0_ptr_s16);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(18, 1, {(stai_ptr) conv2d_18_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END conv2d_18 */
  /* LITE_KERNEL_SECTION BEGIN conv2d_19 */
  {
      const ai_i8* conv2d_19_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 0);
    const ai_i8* conv2d_19_t_weight_0_ptr_const_s8 = (ai_i8*)(net_ctx->_weights[0] + 11168);
    const ai_i32* conv2d_19_t_weight_1_ptr_const_s32 = (ai_i32*)(net_ctx->_weights[0] + 11936);
    ai_i8* conv2d_19_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_activations[0] + 1456);
    ai_i16* conv2d_19_t_scratch_0_ptr_s16 = (ai_i16*)(net_ctx->_activations[0] + 1200);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(19, 1, {(stai_ptr) conv2d_19_t_in_0_ptr_const_s8});
    
  forward_lite_pw_sssa8_ch(conv2d_19_t_in_0_ptr_const_s8, conv2d_19_t_in_0_shape_w_const_u16, conv2d_19_t_in_0_shape_h_const_u16, conv2d_19_l_stride_1_const_u16, conv2d_19_l_stride_0_const_u16, conv2d_19_t_in_0_shape_ch_const_u16, conv2d_19_t_weight_0_ptr_const_s8, conv2d_19_t_out_0_shape_ch_const_u16, conv2d_19_t_weight_1_ptr_const_s32, conv2d_19_t_in_0_fmt_zero_const_s8, conv2d_19_t_out_0_fmt_zero_const_s8, conv2d_19_t_in_0_fmt_scale_const_f32, conv2d_19_t_out_0_fmt_scale_const_f32, conv2d_19_t_weight_0_fmt_scale_const_f32, conv2d_19_l_out_ch_format_const_layer_format_type, conv2d_19_t_out_0_ptr_s8, 1, 256, conv2d_19_t_scratch_0_ptr_s16);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(19, 1, {(stai_ptr) conv2d_19_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END conv2d_19 */
  /* LITE_KERNEL_SECTION BEGIN eltwise_20 */
  {
    
  forward_lite_eltwise_integer_INT8_eltwise_20(net_ctx);
  }
  /* LITE_KERNEL_SECTION END eltwise_20 */
  /* LITE_KERNEL_SECTION BEGIN pool_23 */
  {
      const ai_i8* pool_23_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 5104);
    ai_i8* pool_23_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_activations[0] + 0);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(23, 1, {(stai_ptr) pool_23_t_in_0_ptr_const_s8});
    
  forward_lite_maxpool_is8os8_scalepos(pool_23_t_in_0_ptr_const_s8, pool_23_t_out_0_ptr_s8, pool_23_t_in_0_shape_w_const_u16, pool_23_t_in_0_shape_h_const_u16, pool_23_t_in_0_shape_ch_const_u16, pool_23_l_pool_size_1_const_u16, pool_23_l_pool_size_0_const_u16, pool_23_l_legacy_pool_pad_1_const_u16, pool_23_l_legacy_pool_pad_0_const_u16, pool_23_l_pool_stride_1_const_u16, pool_23_l_pool_stride_0_const_u16, pool_23_t_out_0_shape_w_const_u16, pool_23_t_out_0_shape_h_const_u16, 1.0f, pool_23_t_in_0_fmt_zero_const_s8, pool_23_t_out_0_fmt_zero_const_s8);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(23, 1, {(stai_ptr) pool_23_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END pool_23 */
  /* LITE_KERNEL_SECTION BEGIN conv2d_26_pad_before */
  {
      const ai_ptr conv2d_26_pad_before_t_in_0_ptr_const_ptr = (ai_ptr)(net_ctx->_activations[0] + 0);
    ai_ptr conv2d_26_pad_before_t_out_0_ptr_ptr = (ai_ptr)(net_ctx->_activations[0] + 800);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(26, 1, {(stai_ptr) conv2d_26_pad_before_t_in_0_ptr_const_ptr});
    
  forward_lite_pad_constant(conv2d_26_pad_before_t_in_0_ptr_const_ptr, conv2d_26_pad_before_t_out_0_ptr_ptr, (ai_handle)(conv2d_26_pad_before_v_pad_constant_value_const_s8), conv2d_26_pad_before_t_in_0_fmt_bitsize_const_s16, conv2d_26_pad_before_t_in_0_shape_h_const_u32, (ai_i32)(1), (ai_i32)(800), (ai_i32)(0), (ai_i32)(0), (ai_i32)(32), (ai_i32)(32));
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(26, 1, {(stai_ptr) conv2d_26_pad_before_t_out_0_ptr_ptr});
  }
  /* LITE_KERNEL_SECTION END conv2d_26_pad_before */
  /* LITE_KERNEL_SECTION BEGIN conv2d_26 */
  {
      const ai_i8* conv2d_26_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 800);
    const ai_i8* conv2d_26_t_weight_0_ptr_const_s8 = (ai_i8*)(net_ctx->_weights[0] + 12064);
    const ai_i32* conv2d_26_t_weight_1_ptr_const_s32 = (ai_i32*)(net_ctx->_weights[0] + 16672);
    ai_i8* conv2d_26_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_activations[0] + 2432);
    ai_i16* conv2d_26_t_scratch_0_ptr_s16 = (ai_i16*)(net_ctx->_activations[0] + 1664);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(26, 1, {(stai_ptr) conv2d_26_t_in_0_ptr_const_s8});
    
  forward_lite_conv2d_deep_sssa8_ch(conv2d_26_t_in_0_ptr_const_s8, conv2d_26_t_in_0_shape_w_const_u16, conv2d_26_t_in_0_shape_h_const_u16, conv2d_26_t_in_0_shape_ch_const_u16, conv2d_26_t_weight_0_ptr_const_s8, conv2d_26_t_out_0_shape_ch_const_u16, conv2d_26_t_weight_0_shape_w_const_u16, conv2d_26_t_weight_0_shape_h_const_u16, conv2d_26_l_stride_1_const_u16, conv2d_26_l_stride_0_const_u16, conv2d_26_t_weight_1_ptr_const_s32, conv2d_26_t_in_0_fmt_zero_const_s8, conv2d_26_t_out_0_fmt_zero_const_s8, conv2d_26_t_in_0_fmt_scale_const_f32, conv2d_26_t_out_0_fmt_scale_const_f32, conv2d_26_t_weight_0_fmt_scale_const_f32, conv2d_26_l_out_ch_format_const_layer_format_type, conv2d_26_t_out_0_ptr_s8, conv2d_26_t_out_0_shape_w_const_u16, conv2d_26_t_out_0_shape_h_const_u16, 1, 1, 768, conv2d_26_t_scratch_0_ptr_s16);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(26, 1, {(stai_ptr) conv2d_26_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END conv2d_26 */
  /* LITE_KERNEL_SECTION BEGIN conv2d_29_pad_before */
  {
      const ai_ptr conv2d_29_pad_before_t_in_0_ptr_const_ptr = (ai_ptr)(net_ctx->_activations[0] + 2432);
    ai_ptr conv2d_29_pad_before_t_out_0_ptr_ptr = (ai_ptr)(net_ctx->_activations[0] + 800);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(29, 1, {(stai_ptr) conv2d_29_pad_before_t_in_0_ptr_const_ptr});
    
  forward_lite_pad_constant(conv2d_29_pad_before_t_in_0_ptr_const_ptr, conv2d_29_pad_before_t_out_0_ptr_ptr, (ai_handle)(conv2d_29_pad_before_v_pad_constant_value_const_s8), conv2d_29_pad_before_t_in_0_fmt_bitsize_const_s16, conv2d_29_pad_before_t_in_0_shape_h_const_u32, (ai_i32)(1), (ai_i32)(1200), (ai_i32)(0), (ai_i32)(0), (ai_i32)(48), (ai_i32)(48));
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(29, 1, {(stai_ptr) conv2d_29_pad_before_t_out_0_ptr_ptr});
  }
  /* LITE_KERNEL_SECTION END conv2d_29_pad_before */
  /* LITE_KERNEL_SECTION BEGIN conv2d_29 */
  {
      const ai_i8* conv2d_29_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 800);
    const ai_i8* conv2d_29_t_weight_0_ptr_const_s8 = (ai_i8*)(net_ctx->_weights[0] + 16864);
    const ai_i32* conv2d_29_t_weight_1_ptr_const_s32 = (ai_i32*)(net_ctx->_weights[0] + 23776);
    ai_i8* conv2d_29_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_activations[0] + 3056);
    ai_i16* conv2d_29_t_scratch_0_ptr_s16 = (ai_i16*)(net_ctx->_activations[0] + 2096);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(29, 1, {(stai_ptr) conv2d_29_t_in_0_ptr_const_s8});
    
  forward_lite_conv2d_deep_sssa8_ch(conv2d_29_t_in_0_ptr_const_s8, conv2d_29_t_in_0_shape_w_const_u16, conv2d_29_t_in_0_shape_h_const_u16, conv2d_29_t_in_0_shape_ch_const_u16, conv2d_29_t_weight_0_ptr_const_s8, conv2d_29_t_out_0_shape_ch_const_u16, conv2d_29_t_weight_0_shape_w_const_u16, conv2d_29_t_weight_0_shape_h_const_u16, conv2d_29_l_stride_1_const_u16, conv2d_29_l_stride_0_const_u16, conv2d_29_t_weight_1_ptr_const_s32, conv2d_29_t_in_0_fmt_zero_const_s8, conv2d_29_t_out_0_fmt_zero_const_s8, conv2d_29_t_in_0_fmt_scale_const_f32, conv2d_29_t_out_0_fmt_scale_const_f32, conv2d_29_t_weight_0_fmt_scale_const_f32, conv2d_29_l_out_ch_format_const_layer_format_type, conv2d_29_t_out_0_ptr_s8, conv2d_29_t_out_0_shape_w_const_u16, conv2d_29_t_out_0_shape_h_const_u16, 1, 1, 960, conv2d_29_t_scratch_0_ptr_s16);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(29, 1, {(stai_ptr) conv2d_29_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END conv2d_29 */
  /* LITE_KERNEL_SECTION BEGIN conv2d_30 */
  {
      const ai_i8* conv2d_30_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 0);
    const ai_i8* conv2d_30_t_weight_0_ptr_const_s8 = (ai_i8*)(net_ctx->_weights[0] + 23968);
    const ai_i32* conv2d_30_t_weight_1_ptr_const_s32 = (ai_i32*)(net_ctx->_weights[0] + 25504);
    ai_i8* conv2d_30_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_activations[0] + 1184);
    ai_i16* conv2d_30_t_scratch_0_ptr_s16 = (ai_i16*)(net_ctx->_activations[0] + 800);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(30, 1, {(stai_ptr) conv2d_30_t_in_0_ptr_const_s8});
    
  forward_lite_pw_sssa8_ch(conv2d_30_t_in_0_ptr_const_s8, conv2d_30_t_in_0_shape_w_const_u16, conv2d_30_t_in_0_shape_h_const_u16, conv2d_30_l_stride_1_const_u16, conv2d_30_l_stride_0_const_u16, conv2d_30_t_in_0_shape_ch_const_u16, conv2d_30_t_weight_0_ptr_const_s8, conv2d_30_t_out_0_shape_ch_const_u16, conv2d_30_t_weight_1_ptr_const_s32, conv2d_30_t_in_0_fmt_zero_const_s8, conv2d_30_t_out_0_fmt_zero_const_s8, conv2d_30_t_in_0_fmt_scale_const_f32, conv2d_30_t_out_0_fmt_scale_const_f32, conv2d_30_t_weight_0_fmt_scale_const_f32, conv2d_30_l_out_ch_format_const_layer_format_type, conv2d_30_t_out_0_ptr_s8, 1, 384, conv2d_30_t_scratch_0_ptr_s16);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(30, 1, {(stai_ptr) conv2d_30_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END conv2d_30 */
  /* LITE_KERNEL_SECTION BEGIN eltwise_31 */
  {
    
  forward_lite_eltwise_integer_INT8_eltwise_31(net_ctx);
  }
  /* LITE_KERNEL_SECTION END eltwise_31 */
  /* LITE_KERNEL_SECTION BEGIN pool_33 */
  {
    
  forward_lite_ap_integer_INT8_pool_33(net_ctx);
  }
  /* LITE_KERNEL_SECTION END pool_33 */
  /* LITE_KERNEL_SECTION BEGIN gemm_34 */
  {
    
  forward_lite_dense_integer_SSSA_ch_gemm_34(net_ctx);
  }
  /* LITE_KERNEL_SECTION END gemm_34 */
  /* LITE_KERNEL_SECTION BEGIN nl_35 */
  {
      ai_i8* nl_35_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_outputs[0] + 0);
    const ai_i8* nl_35_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 192);
    ai_i32* nl_35_t_scratch_0_ptr_s32 = (ai_i32*)(net_ctx->_activations[0] + 204);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(35, 1, {(stai_ptr) nl_35_t_in_0_ptr_const_s8});
    
  forward_lite_nl_softmax_is8os8(nl_35_t_out_0_ptr_s8, nl_35_t_in_0_ptr_const_s8, nl_35_t_in_0_shape_ch_prod_const_u32, 1, 12, 1362253568, 25, -62, nl_35_t_scratch_0_ptr_s32);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(35, 1, {(stai_ptr) nl_35_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END nl_35 */
  return net_ctx->_return_code;
}

/*****************************************************************************/
/*  Getters APIs Section  */
STAI_API_ENTRY
stai_size stai_network_get_context_size()
{
  return (stai_size)STAI_NETWORK_CONTEXT_SIZE;
}

#if defined(HAVE_NETWORK_INFO)
STAI_API_ENTRY
stai_return_code stai_network_get_info(
  stai_network* network,
  stai_network_info* info)
{
  _STAI_CONTEXT_ACQUIRE(net_ctx, network)
  _STAI_SET_ERROR(net_ctx, info==NULL, STAI_ERROR_NETWORK_INVALID_INFO, net_ctx->_return_code)

  // Copy of network info struct
  *info = g_network_info;

  return STAI_SUCCESS;
}
#endif


STAI_API_ENTRY
stai_return_code stai_network_get_activations(
  stai_network* network, stai_ptr* activations, stai_size* n_activations)
{
  _STAI_CONTEXT_ACQUIRE(net_ctx, network)

  _STAI_SET_ERROR(net_ctx, !n_activations, STAI_ERROR_NETWORK_INVALID_API_ARGUMENTS, net_ctx->_return_code)
  *n_activations = STAI_NETWORK_ACTIVATIONS_NUM;
for (stai_size idx=0; activations && (idx<STAI_NETWORK_ACTIVATIONS_NUM); idx++) {
    // get address of the activations buffers
    activations[idx] = net_ctx->_activations[idx];
  }return net_ctx->_return_code;
}


STAI_API_ENTRY
stai_return_code stai_network_get_weights(
  stai_network* network, stai_ptr* weights, stai_size* n_weights)
{
  _STAI_CONTEXT_ACQUIRE(net_ctx, network)
  _STAI_SET_ERROR(net_ctx, !n_weights, STAI_ERROR_NETWORK_INVALID_API_ARGUMENTS, net_ctx->_return_code)
  *n_weights = STAI_NETWORK_WEIGHTS_NUM;
for (stai_size idx=0; weights && (idx<STAI_NETWORK_WEIGHTS_NUM); idx++) {
    // get address of the weights buffers
    weights[idx] = net_ctx->_weights[idx];
  }return net_ctx->_return_code;
}


STAI_API_ENTRY
stai_return_code stai_network_get_inputs(
  stai_network* network, stai_ptr* inputs, stai_size* n_inputs)
{
  _STAI_CONTEXT_ACQUIRE(net_ctx, network)
  _STAI_SET_ERROR(net_ctx, !n_inputs, STAI_ERROR_NETWORK_INVALID_API_ARGUMENTS, net_ctx->_return_code)
  *n_inputs = STAI_NETWORK_IN_NUM;
  for (stai_size idx=0; inputs && (idx<STAI_NETWORK_IN_NUM); idx++) {
    inputs[idx] = net_ctx->_inputs[idx];
  }
  return net_ctx->_return_code;
}


STAI_API_ENTRY
stai_return_code stai_network_get_outputs(
  stai_network* network, stai_ptr* outputs, stai_size* n_outputs)
{
  _STAI_CONTEXT_ACQUIRE(net_ctx, network)
  _STAI_SET_ERROR(net_ctx, !n_outputs, STAI_ERROR_NETWORK_INVALID_API_ARGUMENTS, net_ctx->_return_code)
  *n_outputs = STAI_NETWORK_OUT_NUM;
  for (stai_size idx=0; outputs && (idx<STAI_NETWORK_OUT_NUM); idx++) {
    outputs[idx] = net_ctx->_outputs[idx];
  }
  return net_ctx->_return_code;
}


STAI_API_ENTRY
stai_return_code stai_network_get_error(
  stai_network* network)
{
  _STAI_CONTEXT_ACQUIRE(net_ctx, network)

  /* return 1st generated error or STAI_SUCCESS if no errors so far */
  return net_ctx->_return_code;
}


STAI_API_ENTRY
stai_return_code stai_network_get_states(
  stai_network* network, stai_ptr* states, stai_size* n_states)
{
  _STAI_CONTEXT_ACQUIRE(net_ctx, network)
  _STAI_SET_ERROR(net_ctx, !n_states, STAI_ERROR_NETWORK_INVALID_API_ARGUMENTS, net_ctx->_return_code)
  /* get the number of internals states (supporting multi-heap also for internal states) */
  *n_states = STAI_NETWORK_STATES_NUM;

  STAI_UNUSED(states)
return net_ctx->_return_code;
}


/*****************************************************************************/
/*  Setters APIs Section  */

STAI_API_ENTRY
stai_return_code stai_network_set_activations(
  stai_network* network,
  const stai_ptr* activations,
  const stai_size n_activations)
{
  _STAI_CONTEXT_ACQUIRE(net_ctx, network)
const uintptr_t _activations_alignment[] = STAI_NETWORK_ACTIVATIONS_ALIGNMENTS;
  STAI_PRINT("  [stai_network_set_activations] network(%p) activations[%d]: %p\n\n", net_ctx, n_activations, activations)
  _STAI_SET_ERROR(net_ctx, !activations,
                  STAI_ERROR_NETWORK_INVALID_API_ARGUMENTS, net_ctx->_return_code)
  _STAI_SET_ERROR(net_ctx, n_activations!=STAI_NETWORK_ACTIVATIONS_NUM,
                  STAI_ERROR_NETWORK_INVALID_ACTIVATIONS_NUM, net_ctx->_return_code)

  for (stai_size idx=0; activations && idx<STAI_NETWORK_ACTIVATIONS_NUM; idx++) {
    STAI_PRINT("  activation[%d]: %p\n", idx, activations[idx])
    _STAI_SET_ERROR(net_ctx, activations[idx]==NULL,
                    STAI_ERROR_NETWORK_INVALID_ACTIVATIONS_PTR, net_ctx->_return_code)
    _STAI_SET_ERROR(net_ctx, ((uintptr_t)activations[idx]) & (_activations_alignment[idx]-1),
                    STAI_ERROR_INVALID_BUFFER_ALIGNMENT, net_ctx->_return_code)
    net_ctx->_activations[idx] = activations[idx];
  }
  net_ctx->_inputs[0] = activations[0] + 856;

  net_ctx->_outputs[0] = activations[0] + 0;
_stai_network_check(net_ctx);
  return net_ctx->_return_code;
}


STAI_API_ENTRY
stai_return_code stai_network_set_weights(
  stai_network* network,
  const stai_ptr* weights,
  const stai_size n_weights)
{
  _STAI_CONTEXT_ACQUIRE(net_ctx, network)
const uintptr_t _weights_alignment[] = STAI_NETWORK_WEIGHTS_ALIGNMENTS;
  _STAI_SET_ERROR(net_ctx, !weights,
                  STAI_ERROR_NETWORK_INVALID_API_ARGUMENTS, net_ctx->_return_code)
  _STAI_SET_ERROR(net_ctx, n_weights!=STAI_NETWORK_WEIGHTS_NUM,
                  STAI_ERROR_NETWORK_INVALID_WEIGHTS_NUM, net_ctx->_return_code)
  for (stai_size idx=0; weights && idx<STAI_NETWORK_WEIGHTS_NUM; idx++) {
    STAI_PRINT("  weight[%d]: %p\n", idx, weights[idx])
    _STAI_SET_ERROR(net_ctx, weights[idx]==NULL,
                    STAI_ERROR_NETWORK_INVALID_WEIGHTS_PTR, net_ctx->_return_code)
    _STAI_SET_ERROR(net_ctx, ((uintptr_t)weights[idx]) & (_weights_alignment[idx]-1),
                    STAI_ERROR_INVALID_BUFFER_ALIGNMENT, net_ctx->_return_code)
    net_ctx->_weights[idx] = weights[idx];
  }_stai_network_check(net_ctx);
  return net_ctx->_return_code;
}


STAI_API_ENTRY
stai_return_code stai_network_set_inputs(
  stai_network* network,
  const stai_ptr* inputs,
  const stai_size n_inputs)
{
  const uintptr_t _inputs_alignment[] = STAI_NETWORK_IN_ALIGNMENTS;
  _STAI_CONTEXT_ACQUIRE(net_ctx, network)
  _STAI_SET_ERROR(net_ctx, !inputs,
                  STAI_ERROR_NETWORK_INVALID_API_ARGUMENTS, net_ctx->_return_code)
  _STAI_SET_ERROR(net_ctx, n_inputs!=STAI_NETWORK_IN_NUM,
                  STAI_ERROR_NETWORK_INVALID_IN_NUM, net_ctx->_return_code)

  for (stai_size idx=0; inputs && idx<STAI_NETWORK_IN_NUM; idx++) {
    STAI_PRINT("  input[%d]: %p\n", idx, inputs[idx])
    _STAI_SET_ERROR(net_ctx, inputs[idx]==NULL,
                    STAI_ERROR_NETWORK_INVALID_IN_PTR, net_ctx->_return_code)
    _STAI_SET_ERROR(net_ctx, ((uintptr_t)inputs[idx]) & (_inputs_alignment[idx]-1),
                    STAI_ERROR_INVALID_BUFFER_ALIGNMENT, net_ctx->_return_code)
    net_ctx->_inputs[idx] = inputs[idx];
  }

  _stai_network_check(net_ctx);
  return net_ctx->_return_code;
}


STAI_API_ENTRY
stai_return_code stai_network_set_outputs(
  stai_network* network,
  const stai_ptr* outputs,
  const stai_size n_outputs)
{
  const uintptr_t _outputs_alignment[] = STAI_NETWORK_OUT_ALIGNMENTS;
  _STAI_CONTEXT_ACQUIRE(net_ctx, network)
  _STAI_SET_ERROR(net_ctx, !outputs,
                  STAI_ERROR_NETWORK_INVALID_API_ARGUMENTS, net_ctx->_return_code)
  _STAI_SET_ERROR(net_ctx, n_outputs!=STAI_NETWORK_OUT_NUM,
                  STAI_ERROR_NETWORK_INVALID_OUT_NUM, net_ctx->_return_code)

  for (stai_size idx=0; outputs && idx<n_outputs; idx++) {
    STAI_PRINT("  output[%d]: %p\n", idx, outputs[idx])
    _STAI_SET_ERROR(net_ctx, outputs[idx]==NULL,
                    STAI_ERROR_NETWORK_INVALID_OUT_PTR, net_ctx->_return_code)
    _STAI_SET_ERROR(net_ctx, ((uintptr_t)outputs[idx]) & (_outputs_alignment[idx]-1),
                    STAI_ERROR_INVALID_BUFFER_ALIGNMENT, net_ctx->_return_code)
    net_ctx->_outputs[idx] = outputs[idx];
  }

  _stai_network_check(net_ctx);
  return net_ctx->_return_code;
}


STAI_API_ENTRY
stai_return_code stai_network_set_states(
  stai_network* network,
  const stai_ptr* states,
  const stai_size n_states)
{
  _STAI_CONTEXT_ACQUIRE(net_ctx, network)

  STAI_UNUSED(states)
  STAI_UNUSED(n_states)
_stai_network_check(net_ctx);
  return net_ctx->_return_code;
}

STAI_API_ENTRY
stai_return_code stai_network_set_callback(
  stai_network* network, const stai_event_cb cb, void* cb_cookie)
{
  _STAI_CONTEXT_ACQUIRE(net_ctx, network)
  STAI_PRINT("  set_callback %p cb %p cookie %p\n", net_ctx, cb, cb_cookie)
  // _STAI_SET_ERROR(net_ctx, cb==NULL, STAI_ERROR_NETWORK_INVALID_CALLBACK, net_ctx->_return_code)
  net_ctx->_callback = cb;
  net_ctx->_callback_cookie = cb_cookie;
  return net_ctx->_return_code;
}

#undef _STAI_SET_ERROR
#undef _STAI_CONTEXT_ALIGNMENT
#undef _STAI_CONTEXT_ACQUIRE
#undef _STAI_NETWORK_EVENT_NODE_START_CB
#undef _STAI_NETWORK_EVENT_NODE_STOP_CB
#undef _STAI_NETWORK_MODEL_SIGNATURE
#undef _STAI_NETWORK_DATETIME
#undef _STAI_NETWORK_COMPILE_DATETIME

