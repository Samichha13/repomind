#include<iostream>
#include<tree_sitter/api.h>
#include<cstdlib>
#include<cstring>
#include<cstdio>
extern "C" const TSLanguage* tree_sitter_cpp();  //tells this function was compiled as C

std::string text(TSNode n, const char* src){
    uint32_t start=ts_node_start_byte(n);
    uint32_t end=ts_node_end_byte(n);
    return std::string(src+ start,end -start);
}

//recursive func that prints every node's type
void walk(TSNode node, const char* src, std::string current) {
    std::string type=ts_node_type(node);
    if(type=="function_definition"){
        TSNode fdec1=ts_node_child_by_field_name(node,"declarator",10);
        TSNode name = ts_node_child_by_field_name(fdec1,"declarator",10);
        current = text(name,src);
        printf("function %s at line %u\n",current.c_str(),ts_node_start_point(node).row+1);
    }
    if(type== "call_expression"){
        TSNode fn= ts_node_child_by_field_name(node, "function", 8);
        if(strcmp(ts_node_type(fn), "identifier")==0){
            printf("%s -> %s\n", current.c_str(), text(fn, src).c_str());
        }
    }
    uint32_t i=0;
    uint32_t count= ts_node_child_count(node);
    while(i<count){
        TSNode child= ts_node_child(node, i);
        walk(child, src, current);
        i++;
    }
}


int main(){
    const char* code= R"(
    int add(int a,int b){ return a+b;}
    int twice(int x){ return add(x, x);}
    void hello() { twice(3); add(1,2); }
    )";
    TSParser*parser=ts_parser_new();
    ts_parser_set_language(parser, tree_sitter_cpp());
    TSTree* tree= ts_parser_parse_string(parser,nullptr,code,strlen(code));
    TSNode root= ts_tree_root_node(tree);

    walk(root,code,"");

    ts_tree_delete(tree);
    ts_parser_delete(parser);
    return 0;

}
