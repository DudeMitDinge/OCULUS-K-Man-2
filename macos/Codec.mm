// SPDX-License-Identifier: AGPL-3.0-only
#import <Foundation/Foundation.h>
#include "Codec.h"

namespace kman2::vst {
std::shared_ptr<AudioData> decodeClick(const std::string& b64) {
    @autoreleasepool {
        NSData* text=[NSData dataWithBytes:b64.data() length:b64.size()];
        NSData* pcm=[[NSData alloc] initWithBase64EncodedData:text options:0];
        if(!pcm.length || pcm.length % sizeof(float)) return {};
        auto result=std::make_shared<AudioData>(pcm.length/sizeof(float));
        [pcm getBytes:result->data() length:pcm.length];
        return result;
    }
}
std::string encodePCM(std::span<const float> data) {
    @autoreleasepool {
        NSData* pcm=[NSData dataWithBytes:data.data() length:data.size_bytes()];
        return std::string([pcm base64EncodedStringWithOptions:0].UTF8String);
    }
}
}
