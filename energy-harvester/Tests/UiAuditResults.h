#pragma once
#include <ostream>
#include <string>
#include <vector>

// Shared with the console regression: a failed assertion never stops the audit.
struct UiAuditResults {
    explicit UiAuditResults(std::ostream& output):out(output){}
    void check(bool ok,const std::string& message){
        ++checks;const auto line=context.empty()?message:context+": "+message;
        out<<(ok?"PASS ":"FAIL ")<<line<<'\n';if(!ok)failures.push_back(line);
    }
    int finish() const {
        out<<"ENERGY UI AUDIT: "<<checks<<" checks, "<<failures.size()<<" failures\n";
        if(!failures.empty()){
            out<<"All failures:\n";
            for(const auto& failure:failures)out<<"FAIL "<<failure<<'\n';
        }
        return failures.empty()?0:1;
    }
    std::string context;
    int checks=0;
    std::vector<std::string> failures;
private:
    std::ostream& out;
};
