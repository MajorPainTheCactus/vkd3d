/*
 * Copyright 2012 Henri Verbeet
 * Copyright 2019-2025 Elizabeth Figura
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdbool.h>

#define COBJMACROS
#include <d3dcompiler.h>

static HRESULT (WINAPI *pD3DAssemble)(const void *data, SIZE_T datasize, const char *filename,
        const D3D_SHADER_MACRO *defines, ID3DInclude *include, UINT flags, ID3DBlob **shader,
        ID3DBlob **error_messages);

#ifndef D3DCOMPILE_ENABLE_UNBOUNDED_DESCRIPTOR_TABLES
#define D3DCOMPILE_ENABLE_UNBOUNDED_DESCRIPTOR_TABLES (1 << 20)
#endif

enum wined3dc_op
{
    WINED3DC_OP_UNKNOWN,
    WINED3DC_OP_ASSEMBLE,
    WINED3DC_OP_COMPILE,
    WINED3DC_OP_DISASSEMBLE,
    WINED3DC_OP_COMPILE_TO_ASSEMBLY,
    WINED3DC_OP_PREPROCESS,
};

int main(int argc, char *argv[])
{
    enum wined3dc_op operation = WINED3DC_OP_UNKNOWN;
    ID3D10Blob *blob, *blob2, *errors;
    const char *entry_point = "main";
    const char *output_name = NULL;
    const char *input_name = NULL;
    const char *profile = NULL;
    BOOL strip = FALSE;
    bool debug = false;
    SIZE_T data_size;
    struct stat st;
    UINT flags = 0;
    int fd, res;
    void *data;
    HRESULT hr;
    int optc;

    pD3DAssemble = (void *)GetProcAddress(GetModuleHandleA("d3dcompiler_47"), "D3DAssemble");

    while ((optc = getopt(argc, argv, "a:bc:d:E:e:gio:p:O:sS:uW")) != -1)
    {
        switch (optc)
        {
            case 'a':
                if (operation != WINED3DC_OP_UNKNOWN)
                {
                    fprintf(stderr, "Multiple operations specified.\n");
                    return EXIT_FAILURE;
                }
                operation = WINED3DC_OP_ASSEMBLE;
                input_name = optarg;
                break;

            case 'b':
                flags |= D3DCOMPILE_ENABLE_BACKWARDS_COMPATIBILITY;
                break;

            case 'c':
                if (operation != WINED3DC_OP_UNKNOWN)
                {
                    fprintf(stderr, "Multiple operations specified.\n");
                    return EXIT_FAILURE;
                }
                operation = WINED3DC_OP_COMPILE;
                input_name = optarg;
                break;

            case 'd':
                if (operation != WINED3DC_OP_UNKNOWN)
                {
                    fprintf(stderr, "Multiple operations specified.\n");
                    return EXIT_FAILURE;
                }
                operation = WINED3DC_OP_DISASSEMBLE;
                input_name = optarg;
                break;

            case 'E':
                if (operation != WINED3DC_OP_UNKNOWN)
                {
                    fprintf(stderr, "Multiple operations specified.\n");
                    return EXIT_FAILURE;
                }
                operation = WINED3DC_OP_PREPROCESS;
                input_name = optarg;
                break;

            case 'e':
                entry_point = optarg;
                break;

            case 'i':
                flags |= D3DCOMPILE_IEEE_STRICTNESS;
                break;

            case 'g':
                debug = true;
                break;

            case 'o':
                output_name = optarg;
                break;

            case 'p':
                profile = optarg;
                break;

            case 'O':
            {
                char *endptr;
                unsigned int i = strtol(optarg, &endptr, 10);
                if (*endptr || i > 4)
                {
                    fprintf(stderr, "Invalid optimization level %s.\n", optarg);
                    return EXIT_FAILURE;
                }
                switch (i)
                {
                case 0: flags |= D3DCOMPILE_SKIP_OPTIMIZATION; break;
                case 1: flags |= D3DCOMPILE_OPTIMIZATION_LEVEL0; break;
                case 2: break;
                case 3: flags |= D3DCOMPILE_OPTIMIZATION_LEVEL2; break;
                case 4: flags |= D3DCOMPILE_OPTIMIZATION_LEVEL3; break;
                }

                break;
            }

            case 's':
                strip = TRUE;
                break;

            case 'S':
                if (operation != WINED3DC_OP_UNKNOWN)
                {
                    fprintf(stderr, "Multiple operations specified.\n");
                    return EXIT_FAILURE;
                }
                operation = WINED3DC_OP_COMPILE_TO_ASSEMBLY;
                input_name = optarg;
                break;

            case 'u':
                flags |= D3DCOMPILE_ENABLE_UNBOUNDED_DESCRIPTOR_TABLES;
                break;

            case 'W':
                flags |= D3DCOMPILE_SKIP_VALIDATION;
                break;

            default:
                fprintf(stderr, "Unknown option.\n");
                return EXIT_FAILURE;
        }
    }

    if (operation == WINED3DC_OP_UNKNOWN)
    {
        fprintf(stderr, "No operation specified.\n");
        return EXIT_FAILURE;
    }

    if (operation == WINED3DC_OP_COMPILE && !profile)
    {
        fprintf(stderr, "No profile specified.\n");
        return EXIT_FAILURE;
    }

    if (!output_name)
    {
        fprintf(stderr, "No output file specified.\n");
        return EXIT_FAILURE;
    }

    if ((fd = open(input_name, O_RDONLY | O_BINARY)) == -1)
    {
        fprintf(stderr, "Failed to open %s.\n", input_name);
        return EXIT_FAILURE;
    }

    if (fstat(fd, &st) == -1)
    {
        fprintf(stderr, "Failed to stat fd.\n");
        return EXIT_FAILURE;
    }

    data_size = st.st_size;
    if (!(data = malloc(data_size)))
    {
        fprintf(stderr, "Failed to allocate memory.\n");
        return EXIT_FAILURE;
    }

    if ((res = read(fd, data, data_size)) != data_size)
    {
        fprintf(stderr, "Failed to read file.\n");
        return EXIT_FAILURE;
    }

    close(fd);

    switch (operation)
    {
        case WINED3DC_OP_ASSEMBLE:
            if (FAILED(hr = pD3DAssemble(data, data_size, input_name, NULL, NULL, flags, &blob, &errors)))
            {
                fprintf(stderr, "Failed to assemble shader, hr %#x.\n", hr);
                if (errors)
                    fprintf(stderr, "%s\n", (char *)ID3D10Blob_GetBufferPointer(errors));
                return EXIT_FAILURE;
            }
            if (errors)
                fprintf(stderr, "%s\n", (char *)ID3D10Blob_GetBufferPointer(errors));
            break;

        case WINED3DC_OP_COMPILE:
        case WINED3DC_OP_COMPILE_TO_ASSEMBLY:

            flags |= D3DCOMPILE_PREFER_FLOW_CONTROL;

            if (debug)
                flags |= D3DCOMPILE_DEBUG;

            if (!strncmp(profile, "lib_", strlen("lib_")))
                entry_point = NULL;

            if (FAILED(hr = D3DCompile(data, data_size, input_name,
                    NULL, NULL, entry_point, profile, flags, 0, &blob, &errors)))
            {
                fprintf(stderr, "Failed to compile shader, hr %#x.\n", hr);
                if (errors)
                    fprintf(stderr, "%s\n", (char *)ID3D10Blob_GetBufferPointer(errors));
                return EXIT_FAILURE;
            }
            if (errors)
                fprintf(stderr, "%s\n", (char *)ID3D10Blob_GetBufferPointer(errors));

            if (strip)
            {
                if (FAILED(hr = D3DStripShader(ID3D10Blob_GetBufferPointer(blob),
                        ID3D10Blob_GetBufferSize(blob), D3DCOMPILER_STRIP_DEBUG_INFO
                        | D3DCOMPILER_STRIP_REFLECTION_DATA | D3DCOMPILER_STRIP_TEST_BLOBS, &blob2)))
                {
                    fprintf(stderr, "Failed to strip shader, hr %#x.\n", hr);
                    return EXIT_FAILURE;
                }

                ID3D10Blob_Release(blob);
                blob = blob2;
            }

            if (operation == WINED3DC_OP_COMPILE)
                break;

            if (FAILED(hr = D3DDisassemble(ID3D10Blob_GetBufferPointer(blob),
                    ID3D10Blob_GetBufferSize(blob), 0, "", &blob2)))
            {
                fprintf(stderr, "Failed to disassemble shader, hr %#x.\n", hr);
                ID3D10Blob_Release(blob);
                return EXIT_FAILURE;
            }
            ID3D10Blob_Release(blob);
            blob = blob2;
            break;

        case WINED3DC_OP_DISASSEMBLE:
            if (FAILED(hr = D3DDisassemble(data, data_size, 0, "", &blob)))
            {
                fprintf(stderr, "Failed to disassemble shader, hr %#x.\n", hr);
                return EXIT_FAILURE;
            }
            break;

        case WINED3DC_OP_PREPROCESS:
            hr = D3DPreprocess(data, data_size, input_name, NULL, D3D_COMPILE_STANDARD_FILE_INCLUDE, &blob, &errors);
            if (errors)
                fprintf(stderr, "%s\n", (char *)ID3D10Blob_GetBufferPointer(errors));
            if (FAILED(hr))
            {
                fprintf(stderr, "Failed to preprocess shader, hr %#x.\n", hr);
                return EXIT_FAILURE;
            }
            break;

        default:
            fprintf(stderr, "Invalid operation %#x.\n", operation);
            return EXIT_FAILURE;
    }

    data = ID3D10Blob_GetBufferPointer(blob);
    data_size = ID3D10Blob_GetBufferSize(blob);

    if (!strcmp(output_name, "-"))
    {
        _setmode(1, _O_BINARY);
        fd = 1;
    }
    else if ((fd = open(output_name, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, 0640)) == -1)
    {
        fprintf(stderr, "Failed to open %s.\n", output_name);
        return EXIT_FAILURE;
    }

    res = write(fd, data, data_size);
    if (res != data_size)
    {
        fprintf(stderr, "Failed to write file.\n");
        return EXIT_FAILURE;
    }

    close(fd);
    ID3D10Blob_Release(blob);
    return EXIT_SUCCESS;
}
