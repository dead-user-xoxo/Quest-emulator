import json,hashlib,urllib.request,tarfile,sys
L=json.load(open(sys.argv[1]))
def get(url,sha,name):
    urllib.request.urlretrieve(url,name)
    h=hashlib.sha256(open(name,'rb').read()).hexdigest()
    print(name,h==sha); assert h==sha
get(L['url'],L['sha256'],'ffmpeg.tar.xz')
v=L['vulkan_headers']; get(v['url'],v['sha256'],'vk.tar.gz')
tarfile.open('ffmpeg.tar.xz').extractall('.',filter='data')
tarfile.open('vk.tar.gz').extractall('.',filter='data')
