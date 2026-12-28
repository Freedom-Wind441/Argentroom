// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cstddef>
#include <limits>
#include <string_view>
#include <vector>

namespace spk::cpu {
// Linux online CPUs are IDs, not the count returned by hardware_concurrency.
// Parse with a bounded ID space; do not invent contiguous IDs on a readable
// sparse list, and reject duplicates, ranges that overflow, or malformed input.
inline std::vector<int> parse_online_ids(std::string_view text,int capacity){
    if(capacity<=0)return {};
    while(!text.empty()&&(text.back()=='\n'||text.back()=='\r'||text.back()==' '))text.remove_suffix(1);
    std::vector<int> ids;
    std::size_t i=0;
    auto number=[&](int& value){
        if(i>=text.size()||text[i]<'0'||text[i]>'9')return false;
        value=0;
        while(i<text.size()&&text[i]>='0'&&text[i]<='9'){
            const int digit=text[i++]-'0';
            if(value>(std::numeric_limits<int>::max()-digit)/10)return false;
            value=value*10+digit;
        }
        return value<capacity;
    };
    while(i<text.size()){
        int lo=0,hi=0;if(!number(lo))return {};hi=lo;
        if(i<text.size()&&text[i]=='-'){++i;if(!number(hi)||hi<lo)return {};}
        if(!ids.empty()&&lo<=ids.back())return {};
        for(int id=lo;id<=hi;++id)ids.push_back(id);
        if(i==text.size())break;
        if(text[i++]!=','||i==text.size())return {};
    }
    return ids;
}
inline bool complete(const std::vector<unsigned>& values,std::size_t n){
    return n>0&&values.size()==n&&std::all_of(values.begin(),values.end(),[](unsigned v){return v>0;});
}
struct Metrics {
    std::vector<int> ids;
    std::vector<unsigned> freq;
    std::vector<unsigned> capacity;
    const std::vector<unsigned>* classification(bool& eas)const{
        // EAS normalized CPU capacity accounts for differences in work
        // per cycle. Do not equate equal clocks across microarchitectures.
        eas=complete(capacity,ids.size());
        if(eas)return &capacity;
        return complete(freq,ids.size())?&freq:nullptr;
    }
};
inline std::vector<int> big_ids(const Metrics& sample,double ratio,bool& eas){
    const auto* values=sample.classification(eas);
    if(!values||!(ratio>0.0&&ratio<=1.0))return {};
    const unsigned max=*std::max_element(values->begin(),values->end());
    const unsigned threshold=static_cast<unsigned>(ratio*max);
    std::vector<int> selected;
    for(std::size_t i=0;i<sample.ids.size();++i)
        if((*values)[i]>=threshold)selected.push_back(sample.ids[i]);
    return selected;
}
} // namespace spk::cpu
