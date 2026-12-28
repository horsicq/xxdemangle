/* Copyright (c) 2026 hors<horsicq@gmail.com>. SPDX-License-Identifier: MIT */
#include "xxdemangle/xxdemangle.h"
#include <stdio.h>
#include <string.h>
#include "reference_cv_cases.h"

static unsigned checks, failures;
static const char *current;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; if (failures <= 20) fprintf(stderr, "%s:%d: %s: %s\n", __FILE__, __LINE__, current, #c); } } while (0)

static int same(const char *a, const char *b) { return a && b ? !strcmp(a,b) : a == b; }
static int same_type(const xxdemangle_type *a, const xxdemangle_type *b, unsigned depth)
{
    size_t i;
    if (!a || !b) return a == b;
    if (depth > 32 || a->kind != b->kind || a->qualifiers != b->qualifiers || a->bits != b->bits || a->sign != b->sign ||
        a->count != b->count || a->parameter_count != b->parameter_count || a->parameters_complete != b->parameters_complete ||
        a->call != b->call || a->function_qualifiers != b->function_qualifiers || a->ref_qualifier != b->ref_qualifier ||
        a->is_noexcept != b->is_noexcept || !same(a->text,b->text) || !same(a->name,b->name)) return 0;
    if (!same_type(a->target,b->target,depth+1) || !same_type(a->owner,b->owner,depth+1)) return 0;
    for (i=0;i<a->parameter_count;++i) if (!same_type(a->parameters[i],b->parameters[i],depth+1)) return 0;
    return 1;
}

static void identifier_suffix(const xxdemangle_info *info, char suffix[1024])
{
    char base[1024]={0}, full[1024]={0};
    suffix[0]=0;
    CHECK(xxdemangle_identifier(info,0,base,sizeof(base),NULL)==XXDEMANGLE_STATUS_OK);
    CHECK(xxdemangle_identifier(info,XXDEMANGLE_IDENTIFIER_PARAMETERS,full,sizeof(full),NULL)==XXDEMANGLE_STATUS_OK);
    CHECK(!strncmp(full,base,strlen(base)));
    if (!strncmp(full,base,strlen(base))) strcpy(suffix,full+strlen(base));
}

static void pair(const char *symbol, const char *control, xxdemangle_mode mode, const char *expected_text)
{
    xxdemangle_info *a=NULL,*b=NULL;
    char *text=NULL,*expected=NULL,ia[1024],ib[1024];
    const char *params;
    size_t i, n, length;
    current=symbol;
    CHECK(xxdemangle_alloc(symbol,mode,&text)==XXDEMANGLE_STATUS_OK);
    CHECK(xxdemangle_alloc(control,mode,&expected)==XXDEMANGLE_STATUS_OK);
    CHECK(xxdemangle_info_alloc(symbol,mode,&a)==XXDEMANGLE_STATUS_OK);
    CHECK(xxdemangle_info_alloc(control,mode,&b)==XXDEMANGLE_STATUS_OK);
    if (!text || !expected || !a || !b) goto done;
    if (expected_text) CHECK(!strcmp(text,expected_text));
    params=strchr(expected,'('); n=params ? strlen(params) : 0; length=strlen(text);
    CHECK(params && length>=n && !strcmp(text+length-n,params));
    CHECK(a->parameters_complete && b->parameters_complete && a->parameter_count==b->parameter_count);
    if (a->parameter_count==b->parameter_count) for (i=0;i<a->parameter_count;++i) {
        CHECK(same_type(a->parameters[i],b->parameters[i],0));
        CHECK(a->parameters[i]->kind==XXDEMANGLE_TYPE_REFERENCE || a->parameters[i]->kind==XXDEMANGLE_TYPE_RVALUE_REFERENCE);
        CHECK(a->parameters[i]->target && a->parameters[i]->target->kind!=XXDEMANGLE_TYPE_REFERENCE &&
              a->parameters[i]->target->kind!=XXDEMANGLE_TYPE_RVALUE_REFERENCE);
    }
    identifier_suffix(a,ia); identifier_suffix(b,ib);
    CHECK(!strcmp(ia,ib));
done:
    xxdemangle_free(text); xxdemangle_free(expected); xxdemangle_free(a); xxdemangle_free(b);
}

static void stable_extensions(void)
{
    static const struct { const char *symbol,*text,*parameter,*suffix; } cases[] = {
        {"_Z1fRrPi", "f(int* restrict&)", "int* __restrict&", "__int_ptr___restrict_ref"},
        {"_Z1fPU3AS1i", "f(int AS1*)", "int AS1*", "__int_AS1_ptr"}
    };
    size_t i;
    for(i=0;i<sizeof(cases)/sizeof(cases[0]);++i) {
        xxdemangle_info *info=NULL;
        char *text=NULL,suffix[1024];
        current=cases[i].symbol;
        CHECK(xxdemangle_alloc(current,XXDEMANGLE_MODE_GNU_V3,&text)==XXDEMANGLE_STATUS_OK);
        CHECK(text && !strcmp(text,cases[i].text));
        CHECK(xxdemangle_info_alloc(current,XXDEMANGLE_MODE_GNU_V3,&info)==XXDEMANGLE_STATUS_OK);
        if(info && info->parameter_count==1) {
            CHECK(!strcmp(info->parameters[0]->text,cases[i].parameter));
            identifier_suffix(info,suffix); CHECK(!strcmp(suffix,cases[i].suffix));
        } else CHECK(0);
        xxdemangle_free(text); xxdemangle_free(info);
    }
}

int main(void)
{
    static const char *const invalid[]={"_Z1hIRiEvRK", "_Z1hIRiEvRKT_SZZ_"};
    size_t i;
    unsigned automatic;
    for(automatic=0;automatic<2;++automatic) {
        xxdemangle_mode mode=automatic ? XXDEMANGLE_MODE_AUTO : XXDEMANGLE_MODE_GNU_V3;
        for(i=0;i<sizeof(reference_cv_cases)/sizeof(reference_cv_cases[0]);++i)
            pair(reference_cv_cases[i].symbol,reference_cv_cases[i].control,mode,NULL);
        pair("_Z1hIRiEvRKT_","_Z1zRi",mode,"void h<int&>(int&)");
        pair("_Z1hIRA3_KiEvRKT_","_Z1zRA3_Ki",mode,NULL);
        for(i=0;i<sizeof(invalid)/sizeof(invalid[0]);++i) {
            char *text=NULL;
            xxdemangle_info *info=NULL;
            current=invalid[i];
            CHECK(xxdemangle_alloc(current,mode,&text)==XXDEMANGLE_STATUS_UNRECOGNIZED && text && !strcmp(text,current));
            CHECK(xxdemangle_info_alloc(current,mode,&info)==XXDEMANGLE_STATUS_UNRECOGNIZED && !info);
            xxdemangle_free(text); xxdemangle_free(info);
        }
        {
            char *text=NULL;
            xxdemangle_info *info=NULL;
            current="_Z1hIRiEvRKT9_";
            CHECK(xxdemangle_alloc(current,mode,&text)==XXDEMANGLE_STATUS_UNRECOGNIZED && text && !strcmp(text,current));
            CHECK(xxdemangle_info_alloc(current,mode,&info)==XXDEMANGLE_STATUS_OK && info &&
                  !info->parameters_complete && info->parameter_count==1);
            if(info && info->parameter_count==1) {
                const xxdemangle_type *parameter=info->parameters[0];
                CHECK(parameter->kind==XXDEMANGLE_TYPE_REFERENCE && parameter->target && parameter->target->kind==XXDEMANGLE_TYPE_UNKNOWN);
            }
            xxdemangle_free(text); xxdemangle_free(info);
        }
    }
    stable_extensions();
    printf("Reference CV: %zu real pairs, %u checks, %u failures\n",sizeof(reference_cv_cases)/sizeof(reference_cv_cases[0]),checks,failures);
    return failures ? 1 : 0;
}
