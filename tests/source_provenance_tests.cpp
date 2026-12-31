#include "ai/source_provenance.hpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>

#include "test_temp_directory.hpp"
namespace {
void require(bool value,const char* message){if(!value) throw std::runtime_error(message);}
void run(){
 const auto path=automindai::test_support::unique_temp_path("automindai_source_provenance_test.bin");
 std::error_code ec; std::filesystem::remove(path,ec);
 automind::ai::SourceProvenance provenance(path);
 automind::ai::KnowledgeSource source{"src-1","Service manual","document","file:///manual.pdf","OEM","2026-12-06T12:00:00Z","sha256:example","Imported for testing"};
 require(provenance.add_source(source).success,"add source");
 require(provenance.attach("record-1","src-1","Torque specification excerpt").success,"attach source");
 require(!provenance.attach("record-1","src-1").success,"reject duplicate link");
 require(!provenance.erase_source("src-1").success,"reject deletion while linked");
 require(provenance.sources_for_record("record-1").size()==1,"lookup source by record");
 require(provenance.records_for_source("src-1").size()==1,"lookup records by source");
 automind::ai::SourceProvenance loaded(path);
 require(loaded.load().success,"reload persisted data");
 require(loaded.link_count()==1 && loaded.sources().size()==1,"persisted counts");
 require(loaded.detach("record-1","src-1").success,"detach source");
 require(loaded.erase_source("src-1").success,"delete detached source");
 std::filesystem::remove(path,ec);
}
}
int main(){try{run();std::cout<<"source_provenance_tests: all checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<"source_provenance_tests: "<<e.what()<<'\n';return 1;}}
