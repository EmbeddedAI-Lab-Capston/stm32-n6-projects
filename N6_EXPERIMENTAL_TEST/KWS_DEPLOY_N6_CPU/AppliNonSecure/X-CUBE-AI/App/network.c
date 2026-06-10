/**
  ******************************************************************************
  * @file    network.c
  * @author  AST Embedded Analytics Research Platform
  * @date    2026-05-30T01:16:35+0300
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
#define _STAI_NETWORK_MODEL_SIGNATURE     "0x8035715e41f9e2f6f4d925c0ea518186"
#define _STAI_NETWORK_DATETIME            "2026-05-30T01:16:35+0300"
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
      STAI_DECLARE_ARRAY(int32_t, 2, 1, 600),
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
      STAI_DECLARE_ARRAY(int32_t, 1, 3928),
      STAI_EMPTY_ARRAY(),
      STAI_EMPTY_ARRAY()),
    },
  .weights = (stai_tensor[STAI_NETWORK_WEIGHTS_NUM]) {
    STAI_INIT_TENSOR(
      (NULL),
      STAI_NETWORK_WEIGHT_1_FLAGS,
      STAI_FORMAT_U8,
      STAI_NETWORK_WEIGHT_1_SIZE_BYTES,
      STAI_DECLARE_ARRAY(int32_t, 1, 196760),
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
AI_INTQ_INFO_LIST_OBJ_DECLARE(serving_default_keras_tensor_280_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.09372316300868988f),
    AI_PACK_INTQ_ZP(29)))

/* Int quant #1 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(gemm_0_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.08367113023996353f),
    AI_PACK_INTQ_ZP(-128)))

/* Int quant #2 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(gemm_0_weights_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 256,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.0019036728190258145f, 0.002022932982072234f, 0.0018401275156065822f, 0.0012021666625514627f, 0.0016215946525335312f, 0.001845283666625619f, 0.0015924684703350067f, 0.001670827274210751f, 0.001973459729924798f, 0.0017105384031310678f, 0.0016887692036107183f, 0.0017194654792547226f, 0.0018133678240701556f, 0.0013786762719973922f, 0.001832951558753848f, 0.0015954688424244523f, 0.001551290275529027f, 0.0014969907933846116f, 0.001704425667412579f, 0.001884007127955556f, 0.0018377082888036966f, 0.0016958119813352823f, 0.0017544985748827457f, 0.0020512868650257587f, 0.0018968592630699277f, 0.0017232286045327783f, 0.0015578616876155138f, 0.001988502684980631f, 0.00228791031986475f, 0.002112864749506116f, 0.0014561915304511786f, 0.001569561194628477f, 0.0015285859117284417f, 0.0018404137808829546f, 0.002300884108990431f, 0.0018437564140185714f, 0.0018215785967186093f, 0.0018755124183371663f, 0.001769864815287292f, 0.0020137091632932425f, 0.002199897775426507f, 0.001728561706840992f, 0.0015476217959076166f, 0.0021125576458871365f, 0.0017308362293988466f, 0.002186823170632124f, 0.0017962559359148145f, 0.0017290256218984723f, 0.001681641093455255f, 0.002185029210522771f, 0.001505339634604752f, 0.0017930906033143401f, 0.001645024516619742f, 0.001714745769277215f, 0.002075374126434326f, 0.0018021848518401384f, 0.0018866303144022822f, 0.0019842740148305893f, 0.002146227052435279f, 0.002045638393610716f, 0.002288775984197855f, 0.0016554961912333965f, 0.002178188879042864f, 0.0017708437517285347f, 0.0020010245498269796f, 0.0016078470507636666f, 0.00236138585023582f, 0.0016578681534156203f, 0.001744244946166873f, 0.0018100320594385266f, 0.0015251300064846873f, 0.0015539440792053938f, 0.00164439482614398f, 0.0019341292791068554f, 0.0019415945280343294f, 0.0017165089957416058f, 0.001689981552772224f, 0.0017186409095302224f, 0.0016599064692854881f, 0.001587186474353075f, 0.0014613663079217076f, 0.0017033863114193082f, 0.001516968011856079f, 0.0017203689785674214f, 0.0017704959027469158f, 0.002066564280539751f, 0.002059955382719636f, 0.0015761416871100664f, 0.0018221850041300058f, 0.0019316227408125997f, 0.0016678760293871164f, 0.0015504598850384355f, 0.0019315361278131604f, 0.001948599354363978f, 0.0017738258466124535f, 0.0017192719969898462f, 0.0018796931253746152f, 0.0020241201855242252f, 0.001653551938943565f, 0.0016633077757433057f, 0.0020638196729123592f, 0.0014955487567931414f, 0.001722161308862269f, 0.0015695194015279412f, 0.002075616270303726f, 0.0014605291653424501f, 0.0020182407461106777f, 0.0015881997533142567f, 0.00234153657220304f, 0.0022123067174106836f, 0.0018396781524643302f, 0.0015428608749061823f, 0.0018172354903072119f, 0.0019485480152070522f, 0.001839444157667458f, 0.0018256858456879854f, 0.001925253658555448f, 0.0018564347410574555f, 0.0016306227771565318f, 0.0017040441744029522f, 0.001960025168955326f, 0.0016613565385341644f, 0.0018876901594921947f, 0.0016810339875519276f, 0.001820709090679884f, 0.0019999081268906593f, 0.0016995046753436327f, 0.0018090533558279276f, 0.00173518480733037f, 0.0020268887747079134f, 0.001802429324015975f, 0.001685508992522955f, 0.002004851121455431f, 0.0014811448054388165f, 0.0016908308025449514f, 0.002020737389102578f, 0.002188937272876501f, 0.0018169532995671034f, 0.0016179077792912722f, 0.002055610530078411f, 0.002197209047153592f, 0.0019768623169511557f, 0.0022170974407345057f, 0.0017997052054852247f, 0.002202176721766591f, 0.0015266932314261794f, 0.001883701072074473f, 0.0017405326943844557f, 0.0020332257263362408f, 0.001756481477059424f, 0.0017079581739380956f, 0.0017636233242228627f, 0.002066379878669977f, 0.0020050734747201204f, 0.001790983835235238f, 0.0016897987807169557f, 0.0015455459943041205f, 0.0015125898644328117f, 0.0020464349072426558f, 0.0017318895552307367f, 0.0020678644068539143f, 0.0016597870271652937f, 0.0016115758335217834f, 0.0017073358176276088f, 0.0015303479740396142f, 0.002005811082199216f, 0.0014548511244356632f, 0.001875517307780683f, 0.0016573063330724835f, 0.0018685032846406102f, 0.0019426045473665f, 0.0020364352967590094f, 0.0016992951277643442f, 0.0023679486475884914f, 0.002302276436239481f, 0.0017529919277876616f, 0.002080059377476573f, 0.0019008336821570992f, 0.001735483412630856f, 0.001889660838060081f, 0.0021273845341056585f, 0.002165895188227296f, 0.0017160431016236544f, 0.002214040607213974f, 0.0024961172603070736f, 0.0016897242749109864f, 0.001807861728593707f, 0.0016278951661661267f, 0.002546085510402918f, 0.001669475925154984f, 0.0019818441942334175f, 0.0021092563401907682f, 0.0017093460774049163f, 0.001909453421831131f, 0.0013863417552784085f, 0.0024770735763013363f, 0.0016804011538624763f, 0.0019065103260800242f, 0.0016211459878832102f, 0.002023030538111925f, 0.0018278746865689754f, 0.0018802675185725093f, 0.0019942992366850376f, 0.001698081148788333f, 0.0018665314419195056f, 0.002119592158123851f, 0.0018464523600414395f, 0.001888946513645351f, 0.0021789814345538616f, 0.002158450661227107f, 0.00153546838555485f, 0.0017369580455124378f, 0.0014893353218212724f, 0.0020704930648207664f, 0.0014804909005761147f, 0.002156465081498027f, 0.002033837838098407f, 0.0017312240088358521f, 0.0016752798110246658f, 0.0017940354300662875f, 0.00226652342826128f, 0.0018695159815251827f, 0.0018174512078985572f, 0.0017297143349424005f, 0.0017029286827892065f, 0.0015476702246814966f, 0.0017994241788983345f, 0.0018616874003782868f, 0.0017321996856480837f, 0.0017259783344343305f, 0.0017189712962135673f, 0.0018636399181559682f, 0.0021821034606546164f, 0.0015410081250593066f, 0.0014942639973014593f, 0.0015483887400478125f, 0.001648485311307013f, 0.0016132497694343328f, 0.0019864647183567286f, 0.0019277825485914946f, 0.0015322735998779535f, 0.00244372827000916f, 0.0014521644916385412f, 0.0017593016382306814f, 0.0018788663437590003f, 0.0022503254003822803f, 0.0014695270219817758f, 0.0020701023750007153f, 0.0017990386113524437f, 0.0021995443385094404f, 0.002036148915067315f, 0.0021994500420987606f, 0.0017832289449870586f, 0.002106437226757407f, 0.0016507691470906138f, 0.0018582590855658054f),
    AI_PACK_INTQ_ZP(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)))

/* Int quant #3 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(gemm_1_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.09570704400539398f),
    AI_PACK_INTQ_ZP(-128)))

/* Int quant #4 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(gemm_1_weights_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 128,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.004130044486373663f, 0.001770824659615755f, 0.0027985447086393833f, 0.0018207774264737964f, 0.002113850088790059f, 0.002302616834640503f, 0.002700460609048605f, 0.0023024650290608406f, 0.0023453175090253353f, 0.002560481196269393f, 0.002409540582448244f, 0.0034902512561529875f, 0.0016983764944598079f, 0.0022377176210284233f, 0.0026276332791894674f, 0.0015568261733278632f, 0.0017067533917725086f, 0.0042779818177223206f, 0.0022234523203223944f, 0.0034710278268903494f, 0.0014909605961292982f, 0.0019244217546656728f, 0.0029414540622383356f, 0.002564895199611783f, 0.0017780347261577845f, 0.002019795123487711f, 0.001735896454192698f, 0.0019544477108865976f, 0.0024441746063530445f, 0.0019871846307069063f, 0.001946173724718392f, 0.002084956271573901f, 0.0018414533697068691f, 0.0019624873530119658f, 0.0022704892326146364f, 0.002428464824333787f, 0.0032362083438783884f, 0.0016412700060755014f, 0.0021239572670310736f, 0.002801178954541683f, 0.0022388917859643698f, 0.0023676978889852762f, 0.0017529112519696355f, 0.0015696457121521235f, 0.002861647866666317f, 0.0019171623280271888f, 0.0033050943166017532f, 0.003107168013229966f, 0.0018557388102635741f, 0.0037580919452011585f, 0.00179017533082515f, 0.0017839105566963553f, 0.0017418197821825743f, 0.00299073476344347f, 0.0022503274958580732f, 0.001943950424902141f, 0.0031848917715251446f, 0.003058812813833356f, 0.0021086682099848986f, 0.0019753819797188044f, 0.0017238985747098923f, 0.002386962529271841f, 0.0035760037135332823f, 0.0028343922458589077f, 0.001781062106601894f, 0.0023309304378926754f, 0.002125500002875924f, 0.002945365384221077f, 0.002368608955293894f, 0.003271272638812661f, 0.0020920552778989077f, 0.00166326854377985f, 0.00411082012578845f, 0.0024030006024986506f, 0.0024368339218199253f, 0.0025036451406776905f, 0.003577176481485367f, 0.0022720908746123314f, 0.0021640071645379066f, 0.004313632380217314f, 0.002571618650108576f, 0.0023296428844332695f, 0.0020287632942199707f, 0.002302793553099036f, 0.0020424011163413525f, 0.001533912611193955f, 0.0023218828719109297f, 0.00217041140422225f, 0.0017390319844707847f, 0.0022586206905543804f, 0.0018179122125729918f, 0.002074258867651224f, 0.001567006460390985f, 0.0013910516863688827f, 0.0026004707906395197f, 0.002772141946479678f, 0.002407468855381012f, 0.0021153634879738092f, 0.0028634124901145697f, 0.0014820961514487863f, 0.0018544794293120503f, 0.0018533918773755431f, 0.0021519942674785852f, 0.0016600236995145679f, 0.0045843529514968395f, 0.0022960274945944548f, 0.0017790822312235832f, 0.001975158927962184f, 0.0024999596644192934f, 0.0025736151728779078f, 0.002302667824551463f, 0.002031647367402911f, 0.0019703488796949387f, 0.0016010063700377941f, 0.0017223680624738336f, 0.0031126763205975294f, 0.00215521058999002f, 0.0019118268974125385f, 0.001567685161717236f, 0.0028064209036529064f, 0.0031478360760957003f, 0.0019711286295205355f, 0.002275423612445593f, 0.0017406229162588716f, 0.0018998332088813186f, 0.0031953181605786085f, 0.002268067793920636f, 0.002522378461435437f),
    AI_PACK_INTQ_ZP(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)))

/* Int quant #5 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(gemm_2_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.08667967468500137f),
    AI_PACK_INTQ_ZP(-128)))

/* Int quant #6 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(gemm_2_weights_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 64,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.002218113513663411f, 0.002567771589383483f, 0.0015480115544050932f, 0.002230042824521661f, 0.0012668271083384752f, 0.0016699719708412886f, 0.002333660377189517f, 0.001342747244052589f, 0.0021204682998359203f, 0.0014105946756899357f, 0.001642055343836546f, 0.0021900711581110954f, 0.001543467747978866f, 0.001755807432346046f, 0.002524163806810975f, 0.0021161811891943216f, 0.0015803748974576592f, 0.002410014159977436f, 0.002070204820483923f, 0.001897771144285798f, 0.001935649081133306f, 0.0019160022493451834f, 0.0018317463109269738f, 0.001967252464964986f, 0.0021182545460760593f, 0.00197198917157948f, 0.0018063101451843977f, 0.0024955901317298412f, 0.003397866152226925f, 0.0021318220533430576f, 0.00209393841214478f, 0.002664715051651001f, 0.0021318593062460423f, 0.0018882052972912788f, 0.0020478609949350357f, 0.001509510213509202f, 0.0020597311668097973f, 0.0019596717320382595f, 0.0024492943193763494f, 0.0023663793690502644f, 0.0015860148705542088f, 0.0017393322195857763f, 0.0019303788430988789f, 0.0017468949081376195f, 0.001657854299992323f, 0.002339243656024337f, 0.0020880992524325848f, 0.0017139149131253362f, 0.00308343512006104f, 0.0019943099468946457f, 0.0021160217002034187f, 0.002419695956632495f, 0.001888229395262897f, 0.001467149704694748f, 0.0019078062614426017f, 0.0014061412075534463f, 0.0014602553565055132f, 0.0023579285480082035f, 0.0017615807009860873f, 0.0017867678543552756f, 0.0015182889765128493f, 0.002738098381087184f, 0.0022766864858567715f, 0.0013803864130750299f),
    AI_PACK_INTQ_ZP(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)))

/* Int quant #7 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(gemm_3_output_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 1,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.21395176649093628f),
    AI_PACK_INTQ_ZP(-47)))

/* Int quant #8 */
AI_INTQ_INFO_LIST_OBJ_DECLARE(gemm_3_weights_array_intq, AI_STATIC,
  AI_BUFFER_META_FLAG_SCALE_FLOAT|AI_BUFFER_META_FLAG_ZEROPOINT_S8, 6,
  AI_PACK_INTQ_INFO(
    AI_PACK_INTQ_SCALE(0.0030985777266323566f, 0.0036459523253142834f, 0.0030723337549716234f, 0.0031661700922995806f, 0.0034126578830182552f, 0.00325910490937531f),
    AI_PACK_INTQ_ZP(0, 0, 0, 0, 0, 0)))



/* Array#0 */
AI_ARRAY_OBJ_DECLARE(
  serving_default_keras_tensor_280_output_array, AI_ARRAY_FORMAT_S8|AI_FMT_FLAG_IS_IO,
  NULL, NULL, 600, AI_STATIC)

/* Array#1 */
AI_ARRAY_OBJ_DECLARE(
  gemm_0_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 256, AI_STATIC)

/* Array#2 */
AI_ARRAY_OBJ_DECLARE(
  gemm_0_weights_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 153600, AI_STATIC)

/* Array#3 */
AI_ARRAY_OBJ_DECLARE(
  gemm_0_bias_array, AI_ARRAY_FORMAT_S32,
  NULL, NULL, 256, AI_STATIC)

/* Array#4 */
AI_ARRAY_OBJ_DECLARE(
  gemm_0_scratch0_array, AI_ARRAY_FORMAT_S16,
  NULL, NULL, 1536, AI_STATIC)

/* Array#5 */
AI_ARRAY_OBJ_DECLARE(
  gemm_1_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 128, AI_STATIC)

/* Array#6 */
AI_ARRAY_OBJ_DECLARE(
  gemm_1_weights_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 32768, AI_STATIC)

/* Array#7 */
AI_ARRAY_OBJ_DECLARE(
  gemm_1_bias_array, AI_ARRAY_FORMAT_S32,
  NULL, NULL, 128, AI_STATIC)

/* Array#8 */
AI_ARRAY_OBJ_DECLARE(
  gemm_1_scratch0_array, AI_ARRAY_FORMAT_S16,
  NULL, NULL, 768, AI_STATIC)

/* Array#9 */
AI_ARRAY_OBJ_DECLARE(
  gemm_2_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 64, AI_STATIC)

/* Array#10 */
AI_ARRAY_OBJ_DECLARE(
  gemm_2_weights_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 8192, AI_STATIC)

/* Array#11 */
AI_ARRAY_OBJ_DECLARE(
  gemm_2_bias_array, AI_ARRAY_FORMAT_S32,
  NULL, NULL, 64, AI_STATIC)

/* Array#12 */
AI_ARRAY_OBJ_DECLARE(
  gemm_2_scratch0_array, AI_ARRAY_FORMAT_S16,
  NULL, NULL, 384, AI_STATIC)

/* Array#13 */
AI_ARRAY_OBJ_DECLARE(
  gemm_3_output_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 6, AI_STATIC)

/* Array#14 */
AI_ARRAY_OBJ_DECLARE(
  gemm_3_weights_array, AI_ARRAY_FORMAT_S8,
  NULL, NULL, 384, AI_STATIC)

/* Array#15 */
AI_ARRAY_OBJ_DECLARE(
  gemm_3_bias_array, AI_ARRAY_FORMAT_S32,
  NULL, NULL, 6, AI_STATIC)

/* Array#16 */
AI_ARRAY_OBJ_DECLARE(
  gemm_3_scratch0_array, AI_ARRAY_FORMAT_S16,
  NULL, NULL, 36, AI_STATIC)



/* Tensor #0 */
AI_TENSOR_OBJ_DECLARE(
  gemm_0_bias, AI_STATIC,
  0, 0x0,
  AI_SHAPE_INIT(4, 1, 256, 1, 1), AI_STRIDE_INIT(4, 4, 4, 1024, 1024),
  1, &gemm_0_bias_array, NULL)

/* Tensor #1 */
AI_TENSOR_OBJ_DECLARE(
  gemm_0_output, AI_STATIC,
  1, 0x1,
  AI_SHAPE_INIT(4, 1, 256, 1, 1), AI_STRIDE_INIT(4, 1, 1, 256, 256),
  1, &gemm_0_output_array, &gemm_0_output_array_intq)

/* Tensor #2 */
AI_TENSOR_OBJ_DECLARE(
  gemm_0_scratch0, AI_STATIC,
  2, 0x0,
  AI_SHAPE_INIT(4, 1, 1536, 1, 1), AI_STRIDE_INIT(4, 2, 2, 3072, 3072),
  1, &gemm_0_scratch0_array, NULL)

/* Tensor #3 */
AI_TENSOR_OBJ_DECLARE(
  gemm_0_weights, AI_STATIC,
  3, 0x1,
  AI_SHAPE_INIT(4, 600, 256, 1, 1), AI_STRIDE_INIT(4, 1, 600, 153600, 153600),
  1, &gemm_0_weights_array, &gemm_0_weights_array_intq)

/* Tensor #4 */
AI_TENSOR_OBJ_DECLARE(
  serving_default_keras_tensor_280_output, AI_STATIC,
  18, 0x1,
  AI_SHAPE_INIT(4, 1, 600, 1, 1), AI_STRIDE_INIT(4, 1, 1, 600, 600),
  1, &serving_default_keras_tensor_280_output_array, &serving_default_keras_tensor_280_output_array_intq)

/* Tensor #5 */
AI_TENSOR_OBJ_DECLARE(
  gemm_1_bias, AI_STATIC,
  4, 0x0,
  AI_SHAPE_INIT(4, 1, 128, 1, 1), AI_STRIDE_INIT(4, 4, 4, 512, 512),
  1, &gemm_1_bias_array, NULL)

/* Tensor #6 */
AI_TENSOR_OBJ_DECLARE(
  gemm_1_output, AI_STATIC,
  5, 0x1,
  AI_SHAPE_INIT(4, 1, 128, 1, 1), AI_STRIDE_INIT(4, 1, 1, 128, 128),
  1, &gemm_1_output_array, &gemm_1_output_array_intq)

/* Tensor #7 */
AI_TENSOR_OBJ_DECLARE(
  gemm_1_scratch0, AI_STATIC,
  6, 0x0,
  AI_SHAPE_INIT(4, 1, 768, 1, 1), AI_STRIDE_INIT(4, 2, 2, 1536, 1536),
  1, &gemm_1_scratch0_array, NULL)

/* Tensor #8 */
AI_TENSOR_OBJ_DECLARE(
  gemm_1_weights, AI_STATIC,
  7, 0x1,
  AI_SHAPE_INIT(4, 256, 128, 1, 1), AI_STRIDE_INIT(4, 1, 256, 32768, 32768),
  1, &gemm_1_weights_array, &gemm_1_weights_array_intq)

/* Tensor #9 */
AI_TENSOR_OBJ_DECLARE(
  gemm_2_bias, AI_STATIC,
  8, 0x0,
  AI_SHAPE_INIT(4, 1, 64, 1, 1), AI_STRIDE_INIT(4, 4, 4, 256, 256),
  1, &gemm_2_bias_array, NULL)

/* Tensor #10 */
AI_TENSOR_OBJ_DECLARE(
  gemm_2_output, AI_STATIC,
  9, 0x1,
  AI_SHAPE_INIT(4, 1, 64, 1, 1), AI_STRIDE_INIT(4, 1, 1, 64, 64),
  1, &gemm_2_output_array, &gemm_2_output_array_intq)

/* Tensor #11 */
AI_TENSOR_OBJ_DECLARE(
  gemm_2_scratch0, AI_STATIC,
  10, 0x0,
  AI_SHAPE_INIT(4, 1, 384, 1, 1), AI_STRIDE_INIT(4, 2, 2, 768, 768),
  1, &gemm_2_scratch0_array, NULL)

/* Tensor #12 */
AI_TENSOR_OBJ_DECLARE(
  gemm_2_weights, AI_STATIC,
  11, 0x1,
  AI_SHAPE_INIT(4, 128, 64, 1, 1), AI_STRIDE_INIT(4, 1, 128, 8192, 8192),
  1, &gemm_2_weights_array, &gemm_2_weights_array_intq)

/* Tensor #13 */
AI_TENSOR_OBJ_DECLARE(
  gemm_3_bias, AI_STATIC,
  12, 0x0,
  AI_SHAPE_INIT(4, 1, 6, 1, 1), AI_STRIDE_INIT(4, 4, 4, 24, 24),
  1, &gemm_3_bias_array, NULL)

/* Tensor #14 */
AI_TENSOR_OBJ_DECLARE(
  gemm_3_output, AI_STATIC,
  13, 0x1,
  AI_SHAPE_INIT(4, 1, 6, 1, 1), AI_STRIDE_INIT(4, 1, 1, 6, 6),
  1, &gemm_3_output_array, &gemm_3_output_array_intq)

/* Tensor #15 */
AI_TENSOR_OBJ_DECLARE(
  gemm_3_scratch0, AI_STATIC,
  14, 0x0,
  AI_SHAPE_INIT(4, 1, 36, 1, 1), AI_STRIDE_INIT(4, 2, 2, 72, 72),
  1, &gemm_3_scratch0_array, NULL)

/* Tensor #16 */
AI_TENSOR_OBJ_DECLARE(
  gemm_3_weights, AI_STATIC,
  15, 0x1,
  AI_SHAPE_INIT(4, 64, 6, 1, 1), AI_STRIDE_INIT(4, 1, 64, 384, 384),
  1, &gemm_3_weights_array, &gemm_3_weights_array_intq)


AI_TENSOR_CHAIN_OBJ_DECLARE(
  gemm_0_chain, AI_STATIC_CONST, 4,
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &serving_default_keras_tensor_280_output),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_0_output),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 2, &gemm_0_weights, &gemm_0_bias),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_0_scratch0)
)

AI_LAYER_OBJ_DECLARE(
  gemm_0_layer, 0,
  DENSE_TYPE, 0x0, NULL,
  dense, forward_dense_integer_SSSA_ch,
  &gemm_0_chain,
  NULL, &gemm_0_layer, AI_STATIC, 
)

AI_TENSOR_CHAIN_OBJ_DECLARE(
  gemm_1_chain, AI_STATIC_CONST, 4,
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_0_output),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_1_output),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 2, &gemm_1_weights, &gemm_1_bias),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_1_scratch0)
)

AI_LAYER_OBJ_DECLARE(
  gemm_1_layer, 1,
  DENSE_TYPE, 0x0, NULL,
  dense, forward_dense_integer_SSSA_ch,
  &gemm_1_chain,
  NULL, &gemm_1_layer, AI_STATIC, 
)

AI_TENSOR_CHAIN_OBJ_DECLARE(
  gemm_2_chain, AI_STATIC_CONST, 4,
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_1_output),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_2_output),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 2, &gemm_2_weights, &gemm_2_bias),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_2_scratch0)
)

AI_LAYER_OBJ_DECLARE(
  gemm_2_layer, 2,
  DENSE_TYPE, 0x0, NULL,
  dense, forward_dense_integer_SSSA_ch,
  &gemm_2_chain,
  NULL, &gemm_2_layer, AI_STATIC, 
)

AI_TENSOR_CHAIN_OBJ_DECLARE(
  gemm_3_chain, AI_STATIC_CONST, 4,
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_2_output),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_3_output),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 2, &gemm_3_weights, &gemm_3_bias),
  AI_TENSOR_LIST_OBJ_INIT(AI_FLAG_NONE, 1, &gemm_3_scratch0)
)

AI_LAYER_OBJ_DECLARE(
  gemm_3_layer, 3,
  DENSE_TYPE, 0x0, NULL,
  dense, forward_dense_integer_SSSA_ch,
  &gemm_3_chain,
  NULL, &gemm_3_layer, AI_STATIC, 
)
/**  Hybrid layers declarations section  *************************************/
void forward_lite_dense_integer_SSSA_ch_gemm_0(_stai_network_context* net_ctx)
{
  serving_default_keras_tensor_280_output_array.data = AI_PTR(net_ctx->_inputs[0] + 0);
  serving_default_keras_tensor_280_output_array.data_start = AI_PTR(net_ctx->_inputs[0] + 0);
  gemm_0_weights_array.data = AI_PTR(net_ctx->_weights[0] + 0);
  gemm_0_weights_array.data_start = AI_PTR(net_ctx->_weights[0] + 0);
  gemm_0_bias_array.data = AI_PTR(net_ctx->_weights[0] + 153600);
  gemm_0_bias_array.data_start = AI_PTR(net_ctx->_weights[0] + 153600);
  gemm_0_scratch0_array.data = AI_PTR(net_ctx->_activations[0] + 600);
  gemm_0_scratch0_array.data_start = AI_PTR(net_ctx->_activations[0] + 600);
  gemm_0_output_array.data = AI_PTR(net_ctx->_activations[0] + 3672);
  gemm_0_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 3672);
  _STAI_NETWORK_EVENT_NODE_START_CB(0, 1, { serving_default_keras_tensor_280_output.data->data});
  forward_dense_integer_SSSA_ch(&gemm_0_layer);
  _STAI_NETWORK_EVENT_NODE_STOP_CB(0, 1, { gemm_0_output.data->data});
}
void forward_lite_dense_integer_SSSA_ch_gemm_1(_stai_network_context* net_ctx)
{
  gemm_0_output_array.data = AI_PTR(net_ctx->_activations[0] + 3672);
  gemm_0_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 3672);
  gemm_1_weights_array.data = AI_PTR(net_ctx->_weights[0] + 154624);
  gemm_1_weights_array.data_start = AI_PTR(net_ctx->_weights[0] + 154624);
  gemm_1_bias_array.data = AI_PTR(net_ctx->_weights[0] + 187392);
  gemm_1_bias_array.data_start = AI_PTR(net_ctx->_weights[0] + 187392);
  gemm_1_scratch0_array.data = AI_PTR(net_ctx->_activations[0] + 0);
  gemm_1_scratch0_array.data_start = AI_PTR(net_ctx->_activations[0] + 0);
  gemm_1_output_array.data = AI_PTR(net_ctx->_activations[0] + 1536);
  gemm_1_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 1536);
  _STAI_NETWORK_EVENT_NODE_START_CB(1, 1, { gemm_0_output.data->data});
  forward_dense_integer_SSSA_ch(&gemm_1_layer);
  _STAI_NETWORK_EVENT_NODE_STOP_CB(1, 1, { gemm_1_output.data->data});
}
void forward_lite_dense_integer_SSSA_ch_gemm_2(_stai_network_context* net_ctx)
{
  gemm_1_output_array.data = AI_PTR(net_ctx->_activations[0] + 1536);
  gemm_1_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 1536);
  gemm_2_weights_array.data = AI_PTR(net_ctx->_weights[0] + 187904);
  gemm_2_weights_array.data_start = AI_PTR(net_ctx->_weights[0] + 187904);
  gemm_2_bias_array.data = AI_PTR(net_ctx->_weights[0] + 196096);
  gemm_2_bias_array.data_start = AI_PTR(net_ctx->_weights[0] + 196096);
  gemm_2_scratch0_array.data = AI_PTR(net_ctx->_activations[0] + 0);
  gemm_2_scratch0_array.data_start = AI_PTR(net_ctx->_activations[0] + 0);
  gemm_2_output_array.data = AI_PTR(net_ctx->_activations[0] + 768);
  gemm_2_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 768);
  _STAI_NETWORK_EVENT_NODE_START_CB(2, 1, { gemm_1_output.data->data});
  forward_dense_integer_SSSA_ch(&gemm_2_layer);
  _STAI_NETWORK_EVENT_NODE_STOP_CB(2, 1, { gemm_2_output.data->data});
}
void forward_lite_dense_integer_SSSA_ch_gemm_3(_stai_network_context* net_ctx)
{
  gemm_2_output_array.data = AI_PTR(net_ctx->_activations[0] + 768);
  gemm_2_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 768);
  gemm_3_weights_array.data = AI_PTR(net_ctx->_weights[0] + 196352);
  gemm_3_weights_array.data_start = AI_PTR(net_ctx->_weights[0] + 196352);
  gemm_3_bias_array.data = AI_PTR(net_ctx->_weights[0] + 196736);
  gemm_3_bias_array.data_start = AI_PTR(net_ctx->_weights[0] + 196736);
  gemm_3_scratch0_array.data = AI_PTR(net_ctx->_activations[0] + 0);
  gemm_3_scratch0_array.data_start = AI_PTR(net_ctx->_activations[0] + 0);
  gemm_3_output_array.data = AI_PTR(net_ctx->_activations[0] + 72);
  gemm_3_output_array.data_start = AI_PTR(net_ctx->_activations[0] + 72);
  _STAI_NETWORK_EVENT_NODE_START_CB(3, 1, { gemm_2_output.data->data});
  forward_dense_integer_SSSA_ch(&gemm_3_layer);
  _STAI_NETWORK_EVENT_NODE_STOP_CB(3, 1, { gemm_3_output.data->data});
}

/*****************************************************************************/






static const ai_u32 nl_4_t_in_0_shape_ch_prod_const_u32 = 6;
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


  /* LITE_KERNEL_SECTION BEGIN gemm_0 */
  {
    
  forward_lite_dense_integer_SSSA_ch_gemm_0(net_ctx);
  }
  /* LITE_KERNEL_SECTION END gemm_0 */
  /* LITE_KERNEL_SECTION BEGIN gemm_1 */
  {
    
  forward_lite_dense_integer_SSSA_ch_gemm_1(net_ctx);
  }
  /* LITE_KERNEL_SECTION END gemm_1 */
  /* LITE_KERNEL_SECTION BEGIN gemm_2 */
  {
    
  forward_lite_dense_integer_SSSA_ch_gemm_2(net_ctx);
  }
  /* LITE_KERNEL_SECTION END gemm_2 */
  /* LITE_KERNEL_SECTION BEGIN gemm_3 */
  {
    
  forward_lite_dense_integer_SSSA_ch_gemm_3(net_ctx);
  }
  /* LITE_KERNEL_SECTION END gemm_3 */
  /* LITE_KERNEL_SECTION BEGIN nl_4 */
  {
      ai_i8* nl_4_t_out_0_ptr_s8 = (ai_i8*)(net_ctx->_outputs[0] + 0);
    const ai_i8* nl_4_t_in_0_ptr_const_s8 = (ai_i8*)(net_ctx->_activations[0] + 72);
    ai_i32* nl_4_t_scratch_0_ptr_s32 = (ai_i32*)(net_ctx->_activations[0] + 80);
  
  _STAI_NETWORK_EVENT_NODE_START_CB(4, 1, {(stai_ptr) nl_4_t_in_0_ptr_const_s8});
    
  forward_lite_nl_softmax_is8os8(nl_4_t_out_0_ptr_s8, nl_4_t_in_0_ptr_const_s8, nl_4_t_in_0_shape_ch_prod_const_u32, 1, 6, 1837831680, 24, -124, nl_4_t_scratch_0_ptr_s32);
    
  _STAI_NETWORK_EVENT_NODE_STOP_CB(4, 1, {(stai_ptr) nl_4_t_out_0_ptr_s8});
  }
  /* LITE_KERNEL_SECTION END nl_4 */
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
  net_ctx->_inputs[0] = activations[0] + 0;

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

