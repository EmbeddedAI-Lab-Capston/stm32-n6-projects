/**
  ******************************************************************************
  * @file    network.c
  * @author  AST Embedded Analytics Research Platform
  * @date    2026-05-30T00:54:27+0300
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

#include "ai_lite_inspect.h"

#include "lite_operators.h"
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
#define _STAI_NETWORK_MODEL_SIGNATURE     "0x25589b9470b526132a86f3766dcf43f3"
#define _STAI_NETWORK_DATETIME            "2026-05-30T00:54:27+0300"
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
      STAI_DECLARE_ARRAY(int32_t, 3, 1, 200, 3),
      STAI_DECLARE_ARRAY(float, 1, 0.09372316300868988f),
      STAI_DECLARE_ARRAY(int16_t, 1, 29)),
    },
    .outputs = (stai_tensor[STAI_NETWORK_OUT_NUM]) {
    STAI_INIT_TENSOR(
      STAI_NETWORK_OUT_1_NAME,
      STAI_NETWORK_OUT_1_FLAGS,
      STAI_NETWORK_OUT_1_FORMAT,
      STAI_NETWORK_OUT_1_SIZE_BYTES,
      STAI_DECLARE_ARRAY(int32_t, 2, 1, 6),
      STAI_DECLARE_ARRAY(float, 1, 0.00390625f),
      STAI_DECLARE_ARRAY(int16_t, 1, -128)),
    },
  .activations = (stai_tensor[STAI_NETWORK_ACTIVATIONS_NUM]) {
    STAI_INIT_TENSOR(
      (NULL),
      STAI_NETWORK_ACTIVATION_1_FLAGS,
      STAI_FORMAT_U8,
      STAI_NETWORK_ACTIVATION_1_SIZE_BYTES,
      STAI_DECLARE_ARRAY(int32_t, 1, 21120),
      STAI_EMPTY_ARRAY(),
      STAI_EMPTY_ARRAY()),
    },
  .weights = (stai_tensor[STAI_NETWORK_WEIGHTS_NUM]) {
    STAI_INIT_TENSOR(
      (NULL),
      STAI_NETWORK_WEIGHT_1_FLAGS,
      STAI_FORMAT_U8,
      STAI_NETWORK_WEIGHT_1_SIZE_BYTES,
      STAI_DECLARE_ARRAY(int32_t, 1, 56280),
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
AI_INTQ_INFO_LIST_OBJ_DECLARE(conv2d_1_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.09302803874015808f),
    AI_PACK_INTQ_ZP(-128)))

/* Int quant #1 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(eltwise_2_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.0957566574215889f),
    AI_PACK_INTQ_ZP(-121)))

/* Int quant #2 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(tfl_pseudo_qconst11_4D_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.04964260011911392f),
    AI_PACK_INTQ_ZP(-128)))

/* Int quant #3 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(eltwise_3_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.09507423639297485f),
    AI_PACK_INTQ_ZP(-121)))

/* Int quant #4 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(tfl_pseudo_qconst10_4D_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.0028685054276138544f),
    AI_PACK_INTQ_ZP(115)))

/* Int quant #5 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(conv2d_9_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.16863936185836792f),
    AI_PACK_INTQ_ZP(-128)))

/* Int quant #6 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(eltwise_10_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.17168183624744415f),
    AI_PACK_INTQ_ZP(-123)))

/* Int quant #7 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(tfl_pseudo_qconst7_4D_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.08695994317531586f),
    AI_PACK_INTQ_ZP(-128)))

/* Int quant #8 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(eltwise_11_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.1711178869009018f),
    AI_PACK_INTQ_ZP(-123)))

/* Int quant #9 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(tfl_pseudo_qconst6_4D_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.00304248183965683f),
    AI_PACK_INTQ_ZP(127)))

/* Int quant #10 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(conv2d_17_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.1843680590391159f),
    AI_PACK_INTQ_ZP(-128)))

/* Int quant #11 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(pool_19_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.06469080597162247f),
    AI_PACK_INTQ_ZP(-128)))

/* Int quant #12 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(gemm_20_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.04388577491044998f),
    AI_PACK_INTQ_ZP(-128)))

/* Int quant #13 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(gemm_20_weights_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 64,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.0023419896606355906f, 0.002897517988458276f, 0.002329618204385042f, 0.002142141107469797f, 0.0023884836118668318f, 0.0027046080213040113f, 0.0019820607267320156f, 0.0030961802694946527f, 0.0029517344664782286f, 0.0018539440352469683f, 0.002330110175535083f, 0.0025564234238117933f, 0.003360736183822155f, 0.0023342568892985582f, 0.0023480241652578115f, 0.0023906799033284187f, 0.0024566887877881527f, 0.002465182449668646f, 0.002818732988089323f, 0.002046018373221159f, 0.002914911601692438f, 0.003366965102031827f, 0.0024555737618356943f, 0.002569852164015174f, 0.002728968160226941f, 0.002106919651851058f, 0.0023202388547360897f, 0.0025815621484071016f, 0.0021949659567326307f, 0.00200943392701447f, 0.0032700595911592245f, 0.0024585705250501633f, 0.0031899616587907076f, 0.002252019941806793f, 0.0025843321345746517f, 0.0024471436627209187f, 0.0021249251440167427f, 0.0026774643920361996f, 0.0029392021242529154f, 0.003105094889178872f, 0.0025892751291394234f, 0.0030076676048338413f, 0.002325714798644185f, 0.002955717034637928f, 0.0024048269260674715f, 0.002286519156768918f, 0.0029525200370699167f, 0.0035080942325294018f, 0.0023021178785711527f, 0.0026038354262709618f, 0.0019258505199104548f, 0.002542228903621435f, 0.002299565589055419f, 0.002587719354778528f, 0.002454262925311923f, 0.002702099736779928f, 0.0027276345063000917f, 0.0030281548388302326f, 0.003134600818157196f, 0.002545807044953108f, 0.0024712232407182455f, 0.0021633717697113752f, 0.0027864573057740927f, 0.0028789977077394724f),
    AI_PACK_INTQ_ZP(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)))

/* Int quant #14 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(gemm_21_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.1528831422328949f),
    AI_PACK_INTQ_ZP(6)))

/* Int quant #15 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(gemm_21_weights_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 6,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.005069073289632797f, 0.004779490176588297f, 0.004812280181795359f, 0.0030379185918718576f, 0.0037199617363512516f, 0.004249348305165768f),
    AI_PACK_INTQ_ZP(0, 0, 0, 0, 0, 0)))



/* Array#0 */
AI_ARRAY_OBJ_DECLARE(
  conv2d_1_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 12800, AI_STATIC)

/* Array#1 */
AI_ARRAY_OBJ_DECLARE(
  eltwise_2_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 12800, AI_STATIC)

/* Array#2 */
AI_ARRAY_OBJ_DECLARE(
  tfl_pseudo_qconst11_4D_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 64, AI_STATIC)

/* Array#3 */
AI_ARRAY_OBJ_DECLARE(
  eltwise_3_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 12800, AI_STATIC)

/* Array#4 */
AI_ARRAY_OBJ_DECLARE(
  tfl_pseudo_qconst10_4D_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 64, AI_STATIC)

/* Array#5 */
AI_ARRAY_OBJ_DECLARE(
  conv2d_9_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 12800, AI_STATIC)

/* Array#6 */
AI_ARRAY_OBJ_DECLARE(
  eltwise_10_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 12800, AI_STATIC)

/* Array#7 */
AI_ARRAY_OBJ_DECLARE(
  tfl_pseudo_qconst7_4D_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 128, AI_STATIC)

/* Array#8 */
AI_ARRAY_OBJ_DECLARE(
  eltwise_11_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 12800, AI_STATIC)

/* Array#9 */
AI_ARRAY_OBJ_DECLARE(
  tfl_pseudo_qconst6_4D_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 128, AI_STATIC)

/* Array#10 */
AI_ARRAY_OBJ_DECLARE(
  conv2d_17_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 3200, AI_STATIC)

/* Array#11 */
AI_ARRAY_OBJ_DECLARE(
  pool_19_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 64, AI_STATIC)

/* Array#12 */
AI_ARRAY_OBJ_DECLARE(
  gemm_20_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 64, AI_STATIC)

/* Array#13 */
AI_ARRAY_OBJ_DECLARE(
  gemm_20_weights_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 4096, AI_STATIC)

/* Array#14 */
AI_ARRAY_OBJ_DECLARE(
  gemm_20_bias_array, AI_ARRAY_FORMAT_S32,
  NULL, NULL, 64, AI_STATIC)

/* Array#15 */
AI_ARRAY_OBJ_DECLARE(
  gemm_20_scratch0_array, AI_ARRAY_FORMAT_S16,
  NULL, NULL, 384, AI_STATIC)

/* Array#16 */
AI_ARRAY_OBJ_DECLARE(
  gemm_21_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 6, AI_STATIC)

/* Array#17 */
AI_ARRAY_OBJ_DECLARE(
  gemm_21_weights_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 384, AI_STATIC)

/* Array#18 */
AI_ARRAY_OBJ_DECLARE(
  gemm_21_bias_array, AI_ARRAY_FORMAT_S32,
  NULL, NULL, 6, AI_STATIC)

/* Array#19 */
AI_ARRAY_OBJ_DECLARE(
  gemm_21_scratch0_array, AI_ARRAY_FORMAT_S16,
  NULL, NULL, 36, AI_STATIC)



/* Tensor #0 */
AI_TENSOR_OBJ_DECLARE(
  conv2d_1_output, AI_STATIC,
  7, 0x1,
  AI_SHAPE_INIT(4, 1, 64, 200, 1), AI_STRIDE_INIT(4, 1, 1, 64, 12800),
  1, &conv2d_1_output_array, &conv2d_1_output_array_intq)

/* Tensor #1 */
AI_TENSOR_OBJ_DECLARE(
  eltwise_2_output, AI_STATIC,
  17, 0x1,
  AI_SHAPE_INIT(4, 1, 64, 200, 1), AI_STRIDE_INIT(4, 1, 1, 64, 12800),
  1, &eltwise_2_output_array, &eltwise_2_output_array_intq)

/* Tensor #2 */
AI_TENSOR_OBJ_DECLARE(
  tfl_pseudo_qconst11_4D, AI_STATIC,
  35, 0x1,
  AI_SHAPE_INIT(4, 1, 64, 1, 1), AI_STRIDE_INIT(4, 1, 1, 64, 64),
  1, &tfl_pseudo_qconst11_4D_array, &tfl_pseudo_qconst11_4D_array_intq)

/* Tensor #3 */
AI_TENSOR_OBJ_DECLARE(
  eltwise_3_output, AI_STATIC,
  18, 0x1,
  AI_SHAPE_INIT(4, 1, 64, 200, 1), AI_STRIDE_INIT(4, 1, 1, 64, 12800),
  1, &eltwise_3_output_array, &eltwise_3_output_array_intq)

/* Tensor #4 */
AI_TENSOR_OBJ_DECLARE(
  tfl_pseudo_qconst10_4D, AI_STATIC,
  34, 0x1,
  AI_SHAPE_INIT(4, 1, 64, 1, 1), AI_STRIDE_INIT(4, 1, 1, 64, 64),
  1, &tfl_pseudo_qconst10_4D_array, &tfl_pseudo_qconst10_4D_array_intq)

/* Tensor #5 */
AI_TENSOR_OBJ_DECLARE(
  conv2d_9_output, AI_STATIC,
  11, 0x1,
  AI_SHAPE_INIT(4, 1, 128, 100, 1), AI_STRIDE_INIT(4, 1, 1, 128, 12800),
  1, &conv2d_9_output_array, &conv2d_9_output_array_intq)

/* Tensor #6 */
AI_TENSOR_OBJ_DECLARE(
  eltwise_10_output, AI_STATIC,
  15, 0x1,
  AI_SHAPE_INIT(4, 1, 128, 100, 1), AI_STRIDE_INIT(4, 1, 1, 128, 12800),
  1, &eltwise_10_output_array, &eltwise_10_output_array_intq)

/* Tensor #7 */
AI_TENSOR_OBJ_DECLARE(
  tfl_pseudo_qconst7_4D, AI_STATIC,
  37, 0x1,
  AI_SHAPE_INIT(4, 1, 128, 1, 1), AI_STRIDE_INIT(4, 1, 1, 128, 128),
  1, &tfl_pseudo_qconst7_4D_array, &tfl_pseudo_qconst7_4D_array_intq)

/* Tensor #8 */
AI_TENSOR_OBJ_DECLARE(
  eltwise_11_output, AI_STATIC,
  16, 0x1,
  AI_SHAPE_INIT(4, 1, 128, 100, 1), AI_STRIDE_INIT(4, 1, 1, 128, 12800),
  1, &eltwise_11_output_array, &eltwise_11_output_array_intq)

/* Tensor #9 */
AI_TENSOR_OBJ_DECLARE(
  tfl_pseudo_qconst6_4D, AI_STATIC,
  36, 0x1,
  AI_SHAPE_INIT(4, 1, 128, 1, 1), AI_STRIDE_INIT(4, 1, 1, 128, 128),
  1, &tfl_pseudo_qconst6_4D_array, &tfl_pseudo_qconst6_4D_array_intq)

/* Tensor #10 */
AI_TENSOR_OBJ_DECLARE(
  conv2d_17_output0, AI_STATIC,
  2, 0x1,
  AI_SHAPE_INIT(4, 1, 64, 1, 50), AI_STRIDE_INIT(4, 1, 1, 64, 64),
  1, &conv2d_17_output_array, &conv2d_17_output_array_intq)

/* Tensor #11 */
AI_TENSOR_OBJ_DECLARE(
  pool_19_output, AI_STATIC,
  30, 0x1,
  AI_SHAPE_INIT(4, 1, 64, 1, 1), AI_STRIDE_INIT(4, 1, 1, 64, 64),
  1, &pool_19_output_array, &pool_19_output_array_intq)

/* Tensor #12 */
AI_TENSOR_OBJ_DECLARE(
  gemm_20_bias, AI_STATIC,
  19, 0x0,
  AI_SHAPE_INIT(4, 1, 64, 1, 1), AI_STRIDE_INIT(4, 4, 4, 256, 256),
  1, &gemm_20_bias_array, NULL)

/* Tensor #13 */
AI_TENSOR_OBJ_DECLARE(
  gemm_20_output, AI_STATIC,
  20, 0x1,
  AI_SHAPE_INIT(4, 1, 64, 1, 1), AI_STRIDE_INIT(4, 1, 1, 64, 64),
  1, &gemm_20_output_array, &gemm_20_output_array_intq)

/* Tensor #14 */
AI_TENSOR_OBJ_DECLARE(
  gemm_20_scratch0, AI_STATIC,
  21, 0x0,
  AI_SHAPE_INIT(4, 1, 384, 1, 1), AI_STRIDE_INIT(4, 2, 2, 768, 768),
  1, &gemm_20_scratch0_array, NULL)

/* Tensor #15 */
AI_TENSOR_OBJ_DECLARE(
  gemm_20_weights, AI_STATIC,
  22, 0x1,
  AI_SHAPE_INIT(4, 64, 64, 1, 1), AI_STRIDE_INIT(4, 1, 64, 4096, 4096),
  1, &gemm_20_weights_array, &gemm_20_weights_array_intq)

/* Tensor #16 */
AI_TENSOR_OBJ_DECLARE(
  gemm_21_bias, AI_STATIC,
  23, 0x0,
  AI_SHAPE_INIT(4, 1, 6, 1, 1), AI_STRIDE_INIT(4, 4, 4, 24, 24),
  1, &gemm_21_bias_array, NULL)

/* Tensor #17 */
AI_TENSOR_OBJ_DECLARE(
  gemm_21_output, AI_STATIC,
  24, 0x1,
  AI_SHAPE_INIT(4, 1, 6, 1, 1), AI_STRIDE_INIT(4, 1, 1, 6, 6),
  1, &gemm_21_output_array, &gemm_21_output_array_intq)

/* Tensor #18 */
AI_TENSOR_OBJ_DECLARE(
  gemm_21_scratch0, AI_STATIC,
  25, 0x0,
  AI_SHAPE_INIT(4, 1, 36, 1, 1), AI_STRIDE_INIT(4, 2, 2, 72, 72),
  1, &gemm_21_scratch0_array, NULL)

/* Tensor #19 */
AI_TENSOR_OBJ_DECLARE(
  gemm_21_weights, AI_STATIC,
  26, 0x1,
  AI_SHAPE_INIT(4, 64, 6, 1, 1), AI_STRIDE_INIT(4, 1, 64, 384, 384),
  1, &gemm_21_weights_array, &gemm_21_weights_array_intq)


AI_TENSOR_CHAIN_OBJ_DECLARE(
  eltwise_2_chain, AI_STATIC_CONST, 4,
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 2, &conv2d_1_output, &tfl_pseudo_qconst11_4D),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &eltwise_2_output),
  AI_TENSOR_LIST_OBJ_EMPTY,
  AI_TENSOR_LIST_OBJ_EMPTY
)

AI_LAYER_OBJ_DECLARE(
  eltwise_2_layer, 2,
  ELTWISE_INTEGER_TYPE, 0x0, NULL,
  eltwise_integer, forward_eltwise_integer_INT8,
  &eltwise_2_chain,
  NULL, &eltwise_2_layer, AI_STATIC, 
  .operation = ai_mul_f32, 
  .buffer_operation = ai_mul_buffer_INT8, 
)

AI_TENSOR_CHAIN_OBJ_DECLARE(
  eltwise_3_chain, AI_STATIC_CONST, 4,
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 2, &eltwise_2_output, &tfl_pseudo_qconst10_4D),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &eltwise_3_output),
  AI_TENSOR_LIST_OBJ_EMPTY,
  AI_TENSOR_LIST_OBJ_EMPTY
)

AI_LAYER_OBJ_DECLARE(
  eltwise_3_layer, 3,
  ELTWISE_INTEGER_TYPE, 0x0, NULL,
  eltwise_integer, forward_eltwise_integer_INT8,
  &eltwise_3_chain,
  NULL, &eltwise_3_layer, AI_STATIC, 
  .operation = ai_sum_f32, 
  .buffer_operation = ai_sum_buffer_INT8, 
)

AI_TENSOR_CHAIN_OBJ_DECLARE(
  eltwise_10_chain, AI_STATIC_CONST, 4,
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 2, &conv2d_9_output, &tfl_pseudo_qconst7_4D),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &eltwise_10_output),
  AI_TENSOR_LIST_OBJ_EMPTY,
  AI_TENSOR_LIST_OBJ_EMPTY
)

AI_LAYER_OBJ_DECLARE(
  eltwise_10_layer, 10,
  ELTWISE_INTEGER_TYPE, 0x0, NULL,
  eltwise_integer, forward_eltwise_integer_INT8,
  &eltwise_10_chain,
  NULL, &eltwise_10_layer, AI_STATIC, 
  .operation = ai_mul_f32, 
  .buffer_operation = ai_mul_buffer_INT8, 
)

AI_TENSOR_CHAIN_OBJ_DECLARE(
  eltwise_11_chain, AI_STATIC_CONST, 4,
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 2, &eltwise_10_output, &tfl_pseudo_qconst6_4D),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &eltwise_11_output),
  AI_TENSOR_LIST_OBJ_EMPTY,
  AI_TENSOR_LIST_OBJ_EMPTY
)

AI_LAYER_OBJ_DECLARE(
  eltwise_11_layer, 11,
  ELTWISE_INTEGER_TYPE, 0x0, NULL,
  eltwise_integer, forward_eltwise_integer_INT8,
  &eltwise_11_chain,
  NULL, &eltwise_11_layer, AI_STATIC, 
  .operation = ai_sum_f32, 
  .buffer_operation = ai_sum_buffer_INT8, 
)

AI_TENSOR_CHAIN_OBJ_DECLARE(
  pool_19_chain, AI_STATIC_CONST, 4,
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &conv2d_17_output0),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &pool_19_output),
  AI_TENSOR_LIST_OBJ_EMPTY,
  AI_TENSOR_LIST_OBJ_EMPTY
)

AI_LAYER_OBJ_DECLARE(
  pool_19_layer, 19,
  POOL_TYPE, 0x0, NULL,
  pool, forward_ap_integer_INT8,
  &pool_19_chain,
  NULL, &pool_19_layer, AI_STATIC, 
  .pool_size = AI_SHAPE_2D_INIT(1, 50), 
  .pool_stride = AI_SHAPE_2D_INIT(1, 50), 
  .pool_pad = AI_SHAPE_INIT(4, 0, 0, 0, 0), 
)

AI_TENSOR_CHAIN_OBJ_DECLARE(
  gemm_20_chain, AI_STATIC_CONST, 4,
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &pool_19_output),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_20_output),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 2, &gemm_20_weights, &gemm_20_bias),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_20_scratch0)
)

AI_LAYER_OBJ_DECLARE(
  gemm_20_layer, 20,
  DENSE_TYPE, 0x0, NULL,
  dense, forward_dense_integer_SSSA_ch,
  &gemm_20_chain,
  NULL, &gemm_20_layer, AI_STATIC, 
)

AI_TENSOR_CHAIN_OBJ_DECLARE(
  gemm_21_chain, AI_STATIC_CONST, 4,
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_20_output),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_21_output),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 2, &gemm_21_weights, &gemm_21_bias),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_21_scratch0)
)

AI_LAYER_OBJ_DECLARE(
  gemm_21_layer, 21,
  DENSE_TYPE, 0x0, NULL,
  dense, forward_dense_integer_SSSA_ch,
  &gemm_21_chain,
  NULL, &gemm_21_layer, AI_STATIC, 
)
/**  Hybrid layers declarations section  *************************************/
void forward_lite_eltwise_integer_INT8_eltwise_2(_stai_network_context* net_ctx)
{
  conv2d_1_output_array.data = AI_PTR(net_ctx->_activations[0] + 1792);
  conv2d_1_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 1792);
  tfl_pseudo_qconst11_4D_array.data = AI_PTR(net_ctx->_weights[0] + 0);
  tfl_pseudo_qconst11_4D_array.data_start = AI_PTR(net_ctx->_weights[0] + 0);
  eltwise_2_output_array.data = AI_PTR(net_ctx->_activations[0] + 1792);
  eltwise_2_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 1792);
  _STAI_NETWORK_EVENT_NODE_START_CB(2, 2, { conv2d_1_output.data->data,tfl_pseudo_qconst11_4D.data->data});
  forward_eltwise_integer_INT8(&eltwise_2_layer);
  _STAI_NETWORK_EVENT_NODE_STOP_CB(2, 1, { eltwise_2_output.data->data});
}
void forward_lite_eltwise_integer_INT8_eltwise_3(_stai_network_context* net_ctx)
{
  eltwise_2_output_array.data = AI_PTR(net_ctx->_activations[0] + 1792);
  eltwise_2_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 1792);
  tfl_pseudo_qconst10_4D_array.data = AI_PTR(net_ctx->_weights[0] + 64);
  tfl_pseudo_qconst10_4D_array.data_start = AI_PTR(net_ctx->_weights[0] + 64);
  eltwise_3_output_array.data = AI_PTR(net_ctx->_activations[0] + 1792);
  eltwise_3_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 1792);
  _STAI_NETWORK_EVENT_NODE_START_CB(3, 2, { eltwise_2_output.data->data,tfl_pseudo_qconst10_4D.data->data});
  forward_eltwise_integer_INT8(&eltwise_3_layer);
  _STAI_NETWORK_EVENT_NODE_STOP_CB(3, 1, { eltwise_3_output.data->data});
}
void forward_lite_eltwise_integer_INT8_eltwise_10(_stai_network_context* net_ctx)
{
  conv2d_9_output_array.data = AI_PTR(net_ctx->_activations[0] + 8320);
  conv2d_9_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 8320);
  tfl_pseudo_qconst7_4D_array.data = AI_PTR(net_ctx->_weights[0] + 128);
  tfl_pseudo_qconst7_4D_array.data_start = AI_PTR(net_ctx->_weights[0] + 128);
  eltwise_10_output_array.data = AI_PTR(net_ctx->_activations[0] + 8320);
  eltwise_10_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 8320);
  _STAI_NETWORK_EVENT_NODE_START_CB(10, 2, { conv2d_9_output.data->data,tfl_pseudo_qconst7_4D.data->data});
  forward_eltwise_integer_INT8(&eltwise_10_layer);
  _STAI_NETWORK_EVENT_NODE_STOP_CB(10, 1, { eltwise_10_output.data->data});
}
void forward_lite_eltwise_integer_INT8_eltwise_11(_stai_network_context* net_ctx)
{
  eltwise_10_output_array.data = AI_PTR(net_ctx->_activations[0] + 8320);
  eltwise_10_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 8320);
  tfl_pseudo_qconst6_4D_array.data = AI_PTR(net_ctx->_weights[0] + 256);
  tfl_pseudo_qconst6_4D_array.data_start = AI_PTR(net_ctx->_weights[0] + 256);
  eltwise_11_output_array.data = AI_PTR(net_ctx->_activations[0] + 8320);
  eltwise_11_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 8320);
  _STAI_NETWORK_EVENT_NODE_START_CB(11, 2, { eltwise_10_output.data->data,tfl_pseudo_qconst6_4D.data->data});
  forward_eltwise_integer_INT8(&eltwise_11_layer);
  _STAI_NETWORK_EVENT_NODE_STOP_CB(11, 1, { eltwise_11_output.data->data});
}
void forward_lite_ap_integer_INT8_pool_19(_stai_network_context* net_ctx)
{
  conv2d_17_output_array.data = AI_PTR(net_ctx->_activations[0] + 2048);
  conv2d_17_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 2048);
  pool_19_output_array.data = AI_PTR(net_ctx->_activations[0] + 0);
  pool_19_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 0);
  _STAI_NETWORK_EVENT_NODE_START_CB(19, 1, { conv2d_17_output0.data->data});
  forward_ap_integer_INT8(&pool_19_layer);
  _STAI_NETWORK_EVENT_NODE_STOP_CB(19, 1, { pool_19_output.data->data});
}
void forward_lite_dense_integer_SSSA_ch_gemm_20(_stai_network_context* net_ctx)
{
  pool_19_output_array.data = AI_PTR(net_ctx->_activations[0] + 0);
  pool_19_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 0);
  gemm_20_weights_array.data = AI_PTR(net_ctx->_weights[0] + 51520);
  gemm_20_weights_array.data_start = AI_PTR(net_ctx->_weights[0] + 51520);
  gemm_20_bias_array.data = AI_PTR(net_ctx->_weights[0] + 55616);
  gemm_20_bias_array.data_start = AI_PTR(net_ctx->_weights[0] + 55616);
  gemm_20_scratch0_array.data = AI_PTR(net_ctx->_activations[0] + 64);
  gemm_20_scratch0_array.data_start = AI_PTR(net_ctx->_activations[0] + 64);
  gemm_20_output_array.data = AI_PTR(net_ctx->_activations[0] + 832);
  gemm_20_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 832);
  _STAI_NETWORK_EVENT_NODE_START_CB(20, 1, { pool_19_output.data->data});
  forward_dense_integer_SSSA_ch(&gemm_20_layer);
  _STAI_NETWORK_EVENT_NODE_STOP_CB(20, 1, { gemm_20_output.data->data});
}
void forward_lite_dense_integer_SSSA_ch_gemm_21(_stai_network_context* net_ctx)
{
  gemm_20_output_array.data = AI_PTR(net_ctx->_activations[0] + 832);
  gemm_20_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 832);
  gemm_21_weights_array.data = AI_PTR(net_ctx->_weights[0] + 55872);
  gemm_21_weights_array.data_start = AI_PTR(net_ctx->_weights[0] + 55872);
  gemm_21_bias_array.data = AI_PTR(net_ctx->_weights[0] + 56256);
  gemm_21_bias_array.data_start = AI_PTR(net_ctx->_weights[0] + 56256);
  gemm_21_scratch0_array.data = AI_PTR(net_ctx->_activations[0] + 0);
  gemm_21_scratch0_array.data_start = AI_PTR(net_ctx->_activations[0] + 0);
  gemm_21_output_array.data = AI_PTR(net_ctx->_activations[0] + 72);
  gemm_21_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 72);
  _STAI_NETWORK_EVENT_NODE_START_CB(21, 1, { gemm_20_output.data->data});
  forward_dense_integer_SSSA_ch(&gemm_21_layer);
  _STAI_NETWORK_EVENT_NODE_STOP_CB(21, 1, { gemm_21_output.data->data});
}

/*****************************************************************************/


static const ai_u16 conv2d_1_t_in_0_shape_w_const_u16 = 200;
static const ai_u16 conv2d_1_t_in_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_1_t_in_0_shape_ch_const_u16 = 3;
static const ai_u16 conv2d_1_t_out_0_shape_ch_const_u16 = 64;
static const ai_u16 conv2d_1_t_weight_0_shape_w_const_u16 = 5;
static const ai_u16 conv2d_1_t_weight_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_1_l_stride_1_const_u16 = 1;
static const ai_u16 conv2d_1_l_stride_0_const_u16 = 1;
static const ai_i32 conv2d_1_l_pad_W_0_const_s32 = 2;
static const ai_i32 conv2d_1_l_pad_H_0_const_s32 = 0;
static const ai_i8 conv2d_1_t_in_0_fmt_zero_const_s8 = 29;
static const ai_i8 conv2d_1_t_out_0_fmt_zero_const_s8 = -128;
static const ai_float conv2d_1_t_in_0_fmt_scale_const_f32 = 0.09372316300868988f;
static const ai_float conv2d_1_t_out_0_fmt_scale_const_f32 = 0.09302803874015808f;
static const ai_float conv2d_1_t_weight_0_fmt_scale_const_f32[] = LITE_ARRAY_VALUES(0.001552816480398178f, 0.0012385855661705136f, 0.0013052637223154306f, 0.0014036500360816717f, 0.0010644468711689115f, 0.0011704987846314907f, 0.0012199736665934324f, 0.0012364372378215194f, 0.0011477464577183127f, 0.000978662632405758f, 0.0010840644827112556f, 0.0013908004621043801f, 0.0012541873147711158f, 0.0011914819478988647f, 0.0015219378983601928f, 0.00137544225435704f, 0.0018039373680949211f, 0.0014249006053432822f, 0.001374518615193665f, 0.0016987425042316318f, 0.0012757721124216914f, 0.0011644834885373712f, 0.0011934936046600342f, 0.0014700702158734202f, 0.0013756814878433943f, 0.001329890568740666f, 0.0013842507032677531f, 0.0012868859339505434f, 0.0010490602580830455f, 0.0017896621720865369f, 0.001751445815898478f, 0.0011487203883007169f, 0.001225807354785502f, 0.001273440895602107f, 0.0013224415015429258f, 0.001066540484316647f, 0.0015485577750951052f, 0.0013917117612436414f, 0.0013075920287519693f, 0.0014447772409766912f, 0.0011635611299425364f, 0.0013410942628979683f, 0.0010515016037970781f, 0.0013561667874455452f, 0.0011810916475951672f, 0.0017422923119738698f, 0.0011734117288142443f, 0.00141602149233222f, 0.001150117488577962f, 0.0011966758174821734f, 0.0014619841240346432f, 0.00138088408857584f, 0.0011817981721833348f, 0.0015185856027528644f, 0.0011766665847972035f, 0.001240780926309526f, 0.0011665767524391413f, 0.0012257308699190617f, 0.001294788089580834f, 0.001201871782541275f, 0.0011051424080505967f, 0.0016627568984404206f, 0.0012765328865498304f, 0.0015058902790769935f);
static const ai_layer_format_type conv2d_1_l_out_ch_format_const_layer_format_type = AI_LAYER_FORMAT_CHANNEL_LAST_VALID;
static const ai_u16 conv2d_1_t_out_0_shape_w_const_u16 = 200;
static const ai_u16 conv2d_1_t_out_0_shape_h_const_u16 = 1;



static const ai_u16 pool_6_t_in_0_shape_w_const_u16 = 200;
static const ai_u16 pool_6_t_in_0_shape_h_const_u16 = 1;
static const ai_u16 pool_6_t_in_0_shape_ch_const_u16 = 64;
static const ai_u16 pool_6_l_pool_size_1_const_u16 = 2;
static const ai_u16 pool_6_l_pool_size_0_const_u16 = 1;
static const ai_u16 pool_6_l_legacy_pool_pad_1_const_u16 = 0;
static const ai_u16 pool_6_l_legacy_pool_pad_0_const_u16 = 0;
static const ai_u16 pool_6_l_pool_stride_1_const_u16 = 2;
static const ai_u16 pool_6_l_pool_stride_0_const_u16 = 1;
static const ai_u16 pool_6_t_out_0_shape_w_const_u16 = 100;
static const ai_u16 pool_6_t_out_0_shape_h_const_u16 = 1;
static const ai_i8 pool_6_t_in_0_fmt_zero_const_s8 = -121;
static const ai_i8 pool_6_t_out_0_fmt_zero_const_s8 = -121;

static const ai_i8 conv2d_9_pad_before_v_pad_constant_value_const_s8[] = LITE_ARRAY_VALUES(-121);
static const ai_i16 conv2d_9_pad_before_t_in_0_fmt_bitsize_const_s16 = 8;
static const ai_u32 conv2d_9_pad_before_t_in_0_shape_h_const_u32 = 1;

static const ai_u16 conv2d_9_t_in_0_shape_w_const_u16 = 102;
static const ai_u16 conv2d_9_t_in_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_9_t_in_0_shape_ch_const_u16 = 64;
static const ai_u16 conv2d_9_t_out_0_shape_ch_const_u16 = 128;
static const ai_u16 conv2d_9_t_weight_0_shape_w_const_u16 = 3;
static const ai_u16 conv2d_9_t_weight_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_9_l_stride_1_const_u16 = 1;
static const ai_u16 conv2d_9_l_stride_0_const_u16 = 1;
static const ai_i8 conv2d_9_t_in_0_fmt_zero_const_s8 = -121;
static const ai_i8 conv2d_9_t_out_0_fmt_zero_const_s8 = -128;
static const ai_float conv2d_9_t_in_0_fmt_scale_const_f32 = 0.09507423639297485f;
static const ai_float conv2d_9_t_out_0_fmt_scale_const_f32 = 0.16863936185836792f;
static const ai_float conv2d_9_t_weight_0_fmt_scale_const_f32[] = LITE_ARRAY_VALUES(0.0015726734418421984f, 0.001953768078237772f, 0.0019114990718662739f, 0.002287558512762189f, 0.0012328048469498754f, 0.0018403641879558563f, 0.002185406628996134f, 0.0020305609796196222f, 0.0013049686094745994f, 0.0014827329432591796f, 0.0014044914860278368f, 0.0016569924773648381f, 0.001883556367829442f, 0.0014283369528129697f, 0.0017007759306579828f, 0.002166055841371417f, 0.0017679546726867557f, 0.0016650771722197533f, 0.0015053838724270463f, 0.001953613944351673f, 0.002088883426040411f, 0.0020301281474530697f, 0.0023178972769528627f, 0.0016247335588559508f, 0.0026978866662830114f, 0.0016535719623789191f, 0.0024048234336078167f, 0.0015525063499808311f, 0.0019271885976195335f, 0.0014370293356478214f, 0.0012761260150000453f, 0.0014649981167167425f, 0.0027710755821317434f, 0.001973226899281144f, 0.0019966443069279194f, 0.0014069715980440378f, 0.001880141207948327f, 0.0014891980681568384f, 0.0017673460533842444f, 0.0020261090248823166f, 0.0016735802637413144f, 0.0018270194996148348f, 0.0019676813390105963f, 0.002050866140052676f, 0.0016115385806187987f, 0.0013939626514911652f, 0.00152138143312186f, 0.0012879843125119805f, 0.0016170099843293428f, 0.0013528827112168074f, 0.0029980260878801346f, 0.0018426793394610286f, 0.0023741815239191055f, 0.0014734768774360418f, 0.002247866243124008f, 0.0014477429213002324f, 0.0017552066128700972f, 0.001742181251756847f, 0.0014462587423622608f, 0.0019124574027955532f, 0.0011703816708177328f, 0.002103465609252453f, 0.00148291839286685f, 0.001924981945194304f, 0.0014641029993072152f, 0.0020331991836428642f, 0.0014931545592844486f, 0.0013120709918439388f, 0.0015355743234977126f, 0.0022864751517772675f, 0.0015939385630190372f, 0.0015247194096446037f, 0.0017191626830026507f, 0.001802732003852725f, 0.0013861003099009395f, 0.00244042812846601f, 0.001996363280341029f, 0.001819209079258144f, 0.0017519249813631177f, 0.0013112692395225167f, 0.0020037915091961622f, 0.0020975926890969276f, 0.0028287183959037066f, 0.0018615185981616378f, 0.0013656049268320203f, 0.001605756813660264f, 0.0016567802522331476f, 0.0018935396801680326f, 0.0014067601878196f, 0.002196168527007103f, 0.0014268787344917655f, 0.001806791522540152f, 0.0016067149117588997f, 0.0021534182596951723f, 0.001481387997046113f, 0.0016738181002438068f, 0.001594557543285191f, 0.0016406497452408075f, 0.001589139923453331f, 0.0017764568328857422f, 0.0021026593167334795f, 0.0028223004192113876f, 0.0017600449500605464f, 0.0014178387355059385f, 0.0011907414300367236f, 0.0015487407799810171f, 0.0016775288386270404f, 0.002661397447809577f, 0.0015999645693227649f, 0.0016904044896364212f, 0.0017460569506511092f, 0.0018329258309677243f, 0.0020249756053090096f, 0.0018137501319870353f, 0.0014660140732303262f, 0.0020096993539482355f, 0.0015744500560685992f, 0.0016940778587013483f, 0.001431516488082707f, 0.0015108480583876371f, 0.0016231727786362171f, 0.0019038213649764657f, 0.0015940244775265455f, 0.001524022314697504f, 0.0015301627572625875f, 0.001363646355457604f, 0.002057665726169944f, 0.001969598000869155f);
static const ai_layer_format_type conv2d_9_l_out_ch_format_const_layer_format_type = AI_LAYER_FORMAT_CHANNEL_LAST_VALID;
static const ai_u16 conv2d_9_t_out_0_shape_w_const_u16 = 100;
static const ai_u16 conv2d_9_t_out_0_shape_h_const_u16 = 1;



static const ai_u16 pool_14_t_in_0_shape_w_const_u16 = 100;
static const ai_u16 pool_14_t_in_0_shape_h_const_u16 = 1;
static const ai_u16 pool_14_t_in_0_shape_ch_const_u16 = 128;
static const ai_u16 pool_14_l_pool_size_1_const_u16 = 2;
static const ai_u16 pool_14_l_pool_size_0_const_u16 = 1;
static const ai_u16 pool_14_l_legacy_pool_pad_1_const_u16 = 0;
static const ai_u16 pool_14_l_legacy_pool_pad_0_const_u16 = 0;
static const ai_u16 pool_14_l_pool_stride_1_const_u16 = 2;
static const ai_u16 pool_14_l_pool_stride_0_const_u16 = 1;
static const ai_u16 pool_14_t_out_0_shape_w_const_u16 = 50;
static const ai_u16 pool_14_t_out_0_shape_h_const_u16 = 1;
static const ai_i8 pool_14_t_in_0_fmt_zero_const_s8 = -123;
static const ai_i8 pool_14_t_out_0_fmt_zero_const_s8 = -123;

static const ai_i8 conv2d_17_pad_before_v_pad_constant_value_const_s8[] = LITE_ARRAY_VALUES(-123);
static const ai_i16 conv2d_17_pad_before_t_in_0_fmt_bitsize_const_s16 = 8;
static const ai_u32 conv2d_17_pad_before_t_in_0_shape_h_const_u32 = 1;

static const ai_u16 conv2d_17_t_in_0_shape_w_const_u16 = 52;
static const ai_u16 conv2d_17_t_in_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_17_t_in_0_shape_ch_const_u16 = 128;
static const ai_u16 conv2d_17_t_out_0_shape_ch_const_u16 = 64;
static const ai_u16 conv2d_17_t_weight_0_shape_w_const_u16 = 3;
static const ai_u16 conv2d_17_t_weight_0_shape_h_const_u16 = 1;
static const ai_u16 conv2d_17_l_stride_1_const_u16 = 1;
static const ai_u16 conv2d_17_l_stride_0_const_u16 = 1;
static const ai_i8 conv2d_17_t_in_0_fmt_zero_const_s8 = -123;
static const ai_i8 conv2d_17_t_out_0_fmt_zero_const_s8 = -128;
static const ai_float conv2d_17_t_in_0_fmt_scale_const_f32 = 0.1711178869009018f;
static const ai_float conv2d_17_t_out_0_fmt_scale_const_f32 = 0.1843680590391159f;
static const ai_float conv2d_17_t_weight_0_fmt_scale_const_f32[] = LITE_ARRAY_VALUES(0.0014538161922246218f, 0.001696310588158667f, 0.0026804052758961916f, 0.001856073853559792f, 0.001984232570976019f, 0.001485369517467916f, 0.0017178738489747047f, 0.0017740637995302677f, 0.0022181645035743713f, 0.0019060199847444892f, 0.0014906392898410559f, 0.0015197964385151863f, 0.0018424721201881766f, 0.0014511006884276867f, 0.0017638817662373185f, 0.0018278451170772314f, 0.0018117903964594007f, 0.0013147970894351602f, 0.0018194791628047824f, 0.002057621954008937f, 0.002382062142714858f, 0.0018757181242108345f, 0.001791238784790039f, 0.0016693408833816648f, 0.0019687609747052193f, 0.0018754474585875869f, 0.002634541131556034f, 0.002190546365454793f, 0.0016890857368707657f, 0.0020873139146715403f, 0.0019865205977112055f, 0.0015422411961480975f, 0.001927239471115172f, 0.0024274091701954603f, 0.0018308869330212474f, 0.0017631055088713765f, 0.002039852552115917f, 0.0018335935892537236f, 0.0025053948629647493f, 0.0019130650907754898f, 0.0017396806506440043f, 0.001950521138496697f, 0.001760747516527772f, 0.0019721738062798977f, 0.0014417858328670263f, 0.0017442191019654274f, 0.0016026465455070138f, 0.0017293825512751937f, 0.0021804259158670902f, 0.002321084262803197f, 0.0014718262245878577f, 0.001951246289536357f, 0.0020493126939982176f, 0.0018353265477344394f, 0.0024460202548652887f, 0.0015630504349246621f, 0.0018940676236525178f, 0.0023391866125166416f, 0.0023022557143121958f, 0.0022905513178557158f, 0.0016964093083515763f, 0.002643854357302189f, 0.0018092544050887227f, 0.00217453227378428f);
static const ai_layer_format_type conv2d_17_l_out_ch_format_const_layer_format_type = AI_LAYER_FORMAT_CHANNEL_LAST_VALID;
static const ai_u16 conv2d_17_t_out_0_shape_w_const_u16 = 50;
static const ai_u16 conv2d_17_t_out_0_shape_h_const_u16 = 1;




static const ai_u32 nl_22_t_in_0_shape_ch_prod_const_u32 = 6;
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


  /* LITE_KERNEL_SECTION BEGIN conv2d_1 */
  {
      const ai_i8* conv2d_1_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_inputs[0] + 0);
    const ai_i8* conv2d_1_t_weight_0_ptr_const_s8 = (ai_i8*)(net_ctx->_weights[0] + 384);
    const ai_i32* conv2d_1_t_weight_1_ptr_const_s32 = (ai_i32*)(net_ctx->_weights[0] + 1344);
    ai_i8* conv2d_1_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_activations[0] + 1792);
    ai_i16* conv2d_1_t_scratch_0_ptr_s16 = (ai_i16*)(net_ctx->_activations[0] + 15192);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(1, 1, {(stai_ptr) conv2d_1_t_in_0_ptr_const_s8});
    
  forward_lite_conv2d_sssa8_ch(conv2d_1_t_in_0_ptr_const_s8, conv2d_1_t_in_0_shape_w_const_u16, conv2d_1_t_in_0_shape_h_const_u16, conv2d_1_t_in_0_shape_ch_const_u16, conv2d_1_t_weight_0_ptr_const_s8, conv2d_1_t_out_0_shape_ch_const_u16, conv2d_1_t_weight_0_shape_w_const_u16, conv2d_1_t_weight_0_shape_h_const_u16, conv2d_1_l_stride_1_const_u16, conv2d_1_l_stride_0_const_u16, conv2d_1_l_pad_W_0_const_s32, conv2d_1_l_pad_H_0_const_s32, conv2d_1_t_weight_1_ptr_const_s32, conv2d_1_t_in_0_fmt_zero_const_s8, conv2d_1_t_out_0_fmt_zero_const_s8, conv2d_1_t_in_0_fmt_scale_const_f32, conv2d_1_t_out_0_fmt_scale_const_f32, conv2d_1_t_weight_0_fmt_scale_const_f32, conv2d_1_l_out_ch_format_const_layer_format_type, conv2d_1_t_out_0_ptr_s8, conv2d_1_t_out_0_shape_w_const_u16, conv2d_1_t_out_0_shape_h_const_u16, 1, 576, conv2d_1_t_scratch_0_ptr_s16);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(1, 1, {(stai_ptr) conv2d_1_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END conv2d_1 */
  /* LITE_KERNEL_SECTION BEGIN eltwise_2 */
  {
    
  forward_lite_eltwise_integer_INT8_eltwise_2(net_ctx);
  }
  /* LITE_KERNEL_SECTION END eltwise_2 */
  /* LITE_KERNEL_SECTION BEGIN eltwise_3 */
  {
    
  forward_lite_eltwise_integer_INT8_eltwise_3(net_ctx);
  }
  /* LITE_KERNEL_SECTION END eltwise_3 */
  /* LITE_KERNEL_SECTION BEGIN pool_6 */
  {
      const ai_i8* pool_6_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 1792);
    ai_i8* pool_6_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_activations[0] + 14592);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(6, 1, {(stai_ptr) pool_6_t_in_0_ptr_const_s8});
    
  forward_lite_maxpool_is8os8_scalepos(pool_6_t_in_0_ptr_const_s8, pool_6_t_out_0_ptr_s8, pool_6_t_in_0_shape_w_const_u16, pool_6_t_in_0_shape_h_const_u16, pool_6_t_in_0_shape_ch_const_u16, pool_6_l_pool_size_1_const_u16, pool_6_l_pool_size_0_const_u16, pool_6_l_legacy_pool_pad_1_const_u16, pool_6_l_legacy_pool_pad_0_const_u16, pool_6_l_pool_stride_1_const_u16, pool_6_l_pool_stride_0_const_u16, pool_6_t_out_0_shape_w_const_u16, pool_6_t_out_0_shape_h_const_u16, 1.0f, pool_6_t_in_0_fmt_zero_const_s8, pool_6_t_out_0_fmt_zero_const_s8);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(6, 1, {(stai_ptr) pool_6_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END pool_6 */
  /* LITE_KERNEL_SECTION BEGIN conv2d_9_pad_before */
  {
      const ai_ptr conv2d_9_pad_before_t_in_0_ptr_const_ptr = (ai_ptr)(net_ctx->_activations[0] + 14592);
    ai_ptr conv2d_9_pad_before_t_out_0_ptr_ptr = (ai_ptr)(net_ctx->_activations[0] + 1792);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(9, 1, {(stai_ptr) conv2d_9_pad_before_t_in_0_ptr_const_ptr});
    
  forward_lite_pad_constant(conv2d_9_pad_before_t_in_0_ptr_const_ptr, conv2d_9_pad_before_t_out_0_ptr_ptr, (ai_handle)(conv2d_9_pad_before_v_pad_constant_value_const_s8), conv2d_9_pad_before_t_in_0_fmt_bitsize_const_s16, conv2d_9_pad_before_t_in_0_shape_h_const_u32, (ai_i32)(1), (ai_i32)(6400), (ai_i32)(0), (ai_i32)(0), (ai_i32)(64), (ai_i32)(64));
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(9, 1, {(stai_ptr) conv2d_9_pad_before_t_out_0_ptr_ptr});
  }
  /* LITE_KERNEL_SECTION END conv2d_9_pad_before */
  /* LITE_KERNEL_SECTION BEGIN conv2d_9 */
  {
      const ai_i8* conv2d_9_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 1792);
    const ai_i8* conv2d_9_t_weight_0_ptr_const_s8 = (ai_i8*)(net_ctx->_weights[0] + 1600);
    const ai_i32* conv2d_9_t_weight_1_ptr_const_s32 = (ai_i32*)(net_ctx->_weights[0] + 26176);
    ai_i8* conv2d_9_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_activations[0] + 8320);
    ai_i16* conv2d_9_t_scratch_0_ptr_s16 = (ai_i16*)(net_ctx->_activations[0] + 0);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(9, 1, {(stai_ptr) conv2d_9_t_in_0_ptr_const_s8});
    
  forward_lite_conv2d_deep_sssa8_ch(conv2d_9_t_in_0_ptr_const_s8, conv2d_9_t_in_0_shape_w_const_u16, conv2d_9_t_in_0_shape_h_const_u16, conv2d_9_t_in_0_shape_ch_const_u16, conv2d_9_t_weight_0_ptr_const_s8, conv2d_9_t_out_0_shape_ch_const_u16, conv2d_9_t_weight_0_shape_w_const_u16, conv2d_9_t_weight_0_shape_h_const_u16, conv2d_9_l_stride_1_const_u16, conv2d_9_l_stride_0_const_u16, conv2d_9_t_weight_1_ptr_const_s32, conv2d_9_t_in_0_fmt_zero_const_s8, conv2d_9_t_out_0_fmt_zero_const_s8, conv2d_9_t_in_0_fmt_scale_const_f32, conv2d_9_t_out_0_fmt_scale_const_f32, conv2d_9_t_weight_0_fmt_scale_const_f32, conv2d_9_l_out_ch_format_const_layer_format_type, conv2d_9_t_out_0_ptr_s8, conv2d_9_t_out_0_shape_w_const_u16, conv2d_9_t_out_0_shape_h_const_u16, 1, 1, 1792, conv2d_9_t_scratch_0_ptr_s16);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(9, 1, {(stai_ptr) conv2d_9_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END conv2d_9 */
  /* LITE_KERNEL_SECTION BEGIN eltwise_10 */
  {
    
  forward_lite_eltwise_integer_INT8_eltwise_10(net_ctx);
  }
  /* LITE_KERNEL_SECTION END eltwise_10 */
  /* LITE_KERNEL_SECTION BEGIN eltwise_11 */
  {
    
  forward_lite_eltwise_integer_INT8_eltwise_11(net_ctx);
  }
  /* LITE_KERNEL_SECTION END eltwise_11 */
  /* LITE_KERNEL_SECTION BEGIN pool_14 */
  {
      const ai_i8* pool_14_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 8320);
    ai_i8* pool_14_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_activations[0] + 0);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(14, 1, {(stai_ptr) pool_14_t_in_0_ptr_const_s8});
    
  forward_lite_maxpool_is8os8_scalepos(pool_14_t_in_0_ptr_const_s8, pool_14_t_out_0_ptr_s8, pool_14_t_in_0_shape_w_const_u16, pool_14_t_in_0_shape_h_const_u16, pool_14_t_in_0_shape_ch_const_u16, pool_14_l_pool_size_1_const_u16, pool_14_l_pool_size_0_const_u16, pool_14_l_legacy_pool_pad_1_const_u16, pool_14_l_legacy_pool_pad_0_const_u16, pool_14_l_pool_stride_1_const_u16, pool_14_l_pool_stride_0_const_u16, pool_14_t_out_0_shape_w_const_u16, pool_14_t_out_0_shape_h_const_u16, 1.0f, pool_14_t_in_0_fmt_zero_const_s8, pool_14_t_out_0_fmt_zero_const_s8);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(14, 1, {(stai_ptr) pool_14_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END pool_14 */
  /* LITE_KERNEL_SECTION BEGIN conv2d_17_pad_before */
  {
      const ai_ptr conv2d_17_pad_before_t_in_0_ptr_const_ptr = (ai_ptr)(net_ctx->_activations[0] + 0);
    ai_ptr conv2d_17_pad_before_t_out_0_ptr_ptr = (ai_ptr)(net_ctx->_activations[0] + 6400);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(17, 1, {(stai_ptr) conv2d_17_pad_before_t_in_0_ptr_const_ptr});
    
  forward_lite_pad_constant(conv2d_17_pad_before_t_in_0_ptr_const_ptr, conv2d_17_pad_before_t_out_0_ptr_ptr, (ai_handle)(conv2d_17_pad_before_v_pad_constant_value_const_s8), conv2d_17_pad_before_t_in_0_fmt_bitsize_const_s16, conv2d_17_pad_before_t_in_0_shape_h_const_u32, (ai_i32)(1), (ai_i32)(6400), (ai_i32)(0), (ai_i32)(0), (ai_i32)(128), (ai_i32)(128));
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(17, 1, {(stai_ptr) conv2d_17_pad_before_t_out_0_ptr_ptr});
  }
  /* LITE_KERNEL_SECTION END conv2d_17_pad_before */
  /* LITE_KERNEL_SECTION BEGIN conv2d_17 */
  {
      const ai_i8* conv2d_17_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 6400);
    const ai_i8* conv2d_17_t_weight_0_ptr_const_s8 = (ai_i8*)(net_ctx->_weights[0] + 26688);
    const ai_i32* conv2d_17_t_weight_1_ptr_const_s32 = (ai_i32*)(net_ctx->_weights[0] + 51264);
    ai_i8* conv2d_17_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_activations[0] + 2048);
    ai_i16* conv2d_17_t_scratch_0_ptr_s16 = (ai_i16*)(net_ctx->_activations[0] + 0);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(17, 1, {(stai_ptr) conv2d_17_t_in_0_ptr_const_s8});
    
  forward_lite_conv2d_deep_sssa8_ch(conv2d_17_t_in_0_ptr_const_s8, conv2d_17_t_in_0_shape_w_const_u16, conv2d_17_t_in_0_shape_h_const_u16, conv2d_17_t_in_0_shape_ch_const_u16, conv2d_17_t_weight_0_ptr_const_s8, conv2d_17_t_out_0_shape_ch_const_u16, conv2d_17_t_weight_0_shape_w_const_u16, conv2d_17_t_weight_0_shape_h_const_u16, conv2d_17_l_stride_1_const_u16, conv2d_17_l_stride_0_const_u16, conv2d_17_t_weight_1_ptr_const_s32, conv2d_17_t_in_0_fmt_zero_const_s8, conv2d_17_t_out_0_fmt_zero_const_s8, conv2d_17_t_in_0_fmt_scale_const_f32, conv2d_17_t_out_0_fmt_scale_const_f32, conv2d_17_t_weight_0_fmt_scale_const_f32, conv2d_17_l_out_ch_format_const_layer_format_type, conv2d_17_t_out_0_ptr_s8, conv2d_17_t_out_0_shape_w_const_u16, conv2d_17_t_out_0_shape_h_const_u16, 1, 1, 2048, conv2d_17_t_scratch_0_ptr_s16);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(17, 1, {(stai_ptr) conv2d_17_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END conv2d_17 */
  /* LITE_KERNEL_SECTION BEGIN pool_19 */
  {
    
  forward_lite_ap_integer_INT8_pool_19(net_ctx);
  }
  /* LITE_KERNEL_SECTION END pool_19 */
  /* LITE_KERNEL_SECTION BEGIN gemm_20 */
  {
    
  forward_lite_dense_integer_SSSA_ch_gemm_20(net_ctx);
  }
  /* LITE_KERNEL_SECTION END gemm_20 */
  /* LITE_KERNEL_SECTION BEGIN gemm_21 */
  {
    
  forward_lite_dense_integer_SSSA_ch_gemm_21(net_ctx);
  }
  /* LITE_KERNEL_SECTION END gemm_21 */
  /* LITE_KERNEL_SECTION BEGIN nl_22 */
  {
      ai_i8* nl_22_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_outputs[0] + 0);
    const ai_i8* nl_22_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 72);
    ai_i32* nl_22_t_scratch_0_ptr_s32 = (ai_i32*)(net_ctx->_activations[0] + 80);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(22, 1, {(stai_ptr) nl_22_t_in_0_ptr_const_s8});
    
  forward_lite_nl_softmax_is8os8(nl_22_t_out_0_ptr_s8, nl_22_t_in_0_ptr_const_s8, nl_22_t_in_0_shape_ch_prod_const_u32, 1, 6, 1313256192, 24, -124, nl_22_t_scratch_0_ptr_s32);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(22, 1, {(stai_ptr) nl_22_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END nl_22 */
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
  net_ctx->_inputs[0] = activations[0] + 14592;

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

